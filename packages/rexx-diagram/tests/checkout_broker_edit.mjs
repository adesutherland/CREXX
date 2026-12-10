// Play the editor's gesture against the scene it received over HTTP.
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {Board} from './miro_sdk_board.mjs';
import {insertScene, reviewScene} from '../examples/miro/board.mjs';

const scene = JSON.parse(readFileSync(0, 'utf8'));
const board = new Board();
assert.deepEqual(await insertScene(board, scene), {nodes: 4, edges: 3});
const initial = await reviewScene(board, scene);
assert.deepEqual(initial.changes, []);
assert.deepEqual(initial.issues, []);

const publisher = Array.from(board.items.values()).find(item =>
    board.metadata.get(item.id).get('crexx-diagram')?.localId === 'publisher');
publisher.y += 101 * scene.pointsToDp;
const moved = await reviewScene(board, scene);
assert.deepEqual(moved.issues, []);
assert.equal(moved.changes.length, 1);
const [change] = moved.changes;
assert.deepEqual([change.op, change.id, change.dx], ['move', 'publisher', 0]);
assert.ok(Math.abs(change.dy - 101) < 1e-8);
console.log(JSON.stringify(moved));
