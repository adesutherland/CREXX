import assert from 'node:assert/strict';

// Store board values separately from the objects returned by the SDK calls.
export class Board {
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
