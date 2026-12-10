import assert from 'node:assert/strict';
import {readFile} from 'node:fs/promises';
import {resolve} from 'node:path';
import {pathToFileURL} from 'node:url';

// Store board values separately from the objects returned by the SDK calls.
class Board {
    items = new Map();
    metadata = new Map();
    appData = new Map();
    nextId = 1;

    add(item) {
        const id = `miro-item-${this.nextId++}`;
        this.items.set(id, {...structuredClone(item), id});
        this.metadata.set(id, new Map());
        return structuredClone(this.items.get(id));
    }

    async createShape(properties) {
        return this.add({type: 'shape', parentId: null, relativeTo: 'canvas_center',
            origin: 'center', rotation: 0, ...properties});
    }

    async createConnector(properties) {
        for (const endpoint of [properties.start, properties.end]) {
            assert.equal(this.items.get(endpoint.item)?.type, 'shape', 'Connector needs a native shape ID');
            assert.equal(endpoint.snapTo, undefined, 'Explicit attachment positions use position only');
            assert.ok(endpoint.position.x >= 0 && endpoint.position.x <= 1);
            assert.ok(endpoint.position.y >= 0 && endpoint.position.y <= 1);
        }
        return this.add({type: 'connector', parentId: null, ...properties});
    }

    async getById(id) {
        if (!this.items.has(id)) throw new Error(`Miro item ${id} was not found`);
        return structuredClone(this.items.get(id));
    }

    async get({type}) {
        const types = Array.isArray(type) ? type : [type];
        return Array.from(this.items.values()).filter(item => types.includes(item.type)).map(item => structuredClone(item));
    }

    async getAppData(key) {
        return structuredClone(this.appData.get(key));
    }

    async setAppData(key, value) {
        this.appData.set(key, structuredClone(value));
    }

    async getMetadata(item, key) {
        return structuredClone(this.metadata.get(item.id).get(key));
    }

    async setMetadata(item, key, value) {
        this.metadata.get(item.id).set(key, structuredClone(value));
    }

    copy(item) {
        const copied = this.add(item);
        this.metadata.set(copied.id, structuredClone(this.metadata.get(item.id)));
        return this.items.get(copied.id);
    }

    remove(item) {
        this.items.delete(item.id);
        this.metadata.delete(item.id);
        for (const connector of this.items.values()) {
            if (connector.start?.item === item.id || connector.end?.item === item.id) this.remove(connector);
        }
    }
}

const bundle = resolve(process.argv[2]);
const {insertScene, reviewScene} = await import(pathToFileURL(resolve(bundle, 'board.mjs')));
const scene = JSON.parse(await readFile(resolve(bundle, 'scene.json'), 'utf8'));
const board = new Board();

const before = await reviewScene(board, scene);
assert.deepEqual(before.changes, []);
assert.ok(before.issues.some(issue => issue.code === 'absent'), JSON.stringify(before));
const unrelated = await board.createShape({shape: 'rectangle', content: 'An existing board item'});
assert.deepEqual(await insertScene(board, scene), {nodes: 4, edges: 3});
assert.deepEqual(await board.getById(unrelated.id), unrelated);

function itemByLabel(type, label) {
    const matches = Array.from(board.items.values()).filter(item => item.type === type &&
        (item.content === `<p>${label}</p>` || item.captions?.some(caption => caption.content === label)));
    assert.equal(matches.length, 1, label);
    return matches[0];
}

const nodes = new Map();
const edges = new Map();
for (const node of scene.nodes) {
    const item = itemByLabel('shape', node.label);
    assert.equal(item.shape, 'rectangle');
    for (const key of ['x', 'y', 'width', 'height']) assert.equal(item[key], node[key], `${node.id} ${key}`);
    nodes.set(node.id, item);
}
for (const edge of scene.edges) {
    const item = itemByLabel('connector', edge.label);
    assert.equal(item.shape, edge.shape);
    assert.deepEqual(item.start, {item: nodes.get(edge.source).id, position: edge.start});
    assert.deepEqual(item.end, {item: nodes.get(edge.target).id, position: edge.end});
    assert.equal(item.captions.length, 1);
    assert.equal(item.style.endStrokeCap, 'filled_triangle');
    edges.set(edge.id, item);
}
for (const [id, item] of [...nodes, ...edges]) {
    const values = Array.from(board.metadata.get(item.id).values());
    assert.equal(values.length, 1, id);
    const metadata = values[0];
    assert.equal(metadata.version, 1, id);
    assert.equal(metadata.view, scene.view, id);
    assert.equal(metadata.revision, scene.revision, id);
    assert.equal(metadata.sourceRevision, scene.sourceRevision, id);
    assert.equal(metadata.localId, id);
    assert.equal(metadata.itemId, item.id);
    assert.equal(metadata.kind, item.type, id);
}

const unedited = await reviewScene(board, scene);
assert.deepEqual(unedited.changes, []);
assert.deepEqual(unedited.issues, []);
const wrongRevision = await reviewScene(board, {...scene, revision: '0'.repeat(64)});
assert.deepEqual(wrongRevision.changes, []);
assert.ok(wrongRevision.issues.some(issue => issue.code === 'scene-mismatch'), JSON.stringify(wrongRevision));
const saved = structuredClone({items: board.items, metadata: board.metadata, appData: board.appData});
await assert.rejects(insertScene(board, scene), /already has a tracked diagram/);
assert.deepEqual({items: board.items, metadata: board.metadata, appData: board.appData}, saved);

const publisher = nodes.get('publisher');
const emit = edges.get('emit');
publisher.x += 48;
emit.captions[0].content = 'Publishes order event';
const review = await reviewScene(board, scene);
assert.equal(review.view, scene.view);
assert.equal(review.revision, scene.revision);
assert.equal(review.sourceRevision, scene.sourceRevision);
assert.deepEqual(review.issues, []);
assert.deepEqual(review.changes, [
    {op: 'move', id: 'publisher', dx: 36, dy: 0},
    {op: 'caption', id: 'emit', label: 'Publishes order event'},
]);
assert.equal(emit.start.item, publisher.id);
assert.equal(edges.get('dispatch').end.item, publisher.id);

publisher.x -= 48;
emit.captions[0].content = 'Publishes event';
const copy = board.copy(publisher);
copy.x += 72;
const copied = await reviewScene(board, scene);
assert.deepEqual(copied.changes, []);
assert.ok(copied.issues.some(issue => issue.code === 'copy' && issue.id === 'publisher'), JSON.stringify(copied));
board.remove(copy);

emit.end.item = nodes.get('money').id;
emit.captions[0].content = 'Publishes somewhere else';
const rewired = await reviewScene(board, scene);
assert.deepEqual(rewired.changes, []);
assert.ok(rewired.issues.some(issue => issue.code === 'rebound' && issue.id === 'emit'), JSON.stringify(rewired));
emit.end.item = nodes.get('kafka').id;

board.remove(publisher);
const deleted = await reviewScene(board, scene);
assert.deepEqual(deleted.changes, []);
for (const id of ['publisher', 'emit', 'dispatch']) {
    assert.ok(deleted.issues.some(issue => issue.code === 'missing' && issue.id === id), JSON.stringify(deleted));
}

console.log(JSON.stringify(review, null, 2));
