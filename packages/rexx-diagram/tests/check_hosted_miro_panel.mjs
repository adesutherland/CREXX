import assert from 'node:assert/strict';
import {readFile} from 'node:fs/promises';

import {Board} from './miro_sdk_board.mjs';
import {insertScene, reviewScene} from '../examples/miro/board.mjs';
import {HostedSession} from '../examples/miro/hosted/session.mjs';

const scene = {version: 1, view: 'checkout', revision: 'drawing-revision',
  sourceRevision: 'source-revision', pointsToDp: 4 / 3, nodes: [
    {id: 'publisher', label: 'Order publisher', x: 0, y: 0, width: 120, height: 60},
    {id: 'kafka', label: 'Kafka', x: 240, y: 0, width: 120, height: 60},
  ], edges: [{id: 'emit', label: 'Publishes event', source: 'publisher', target: 'kafka',
    shape: 'straight', start: {x: 1, y: 0.5}, end: {x: 0, y: 0.5}}]};

class BrowserStorage {
  data = new Map();
  getItem(key) { return this.data.get(key) ?? null; }
  setItem(key, value) { this.data.set(key, value); }
  removeItem(key) { this.data.delete(key); }
}

class MiroBoard extends Board {
  constructor(id) { super(); this.boardId = id; }
  async getInfo() { return {id: this.boardId}; }
}

class Broker {
  token = 'private-editor-credential';
  session = 'paired-session';
  requests = [];
  incoming = [];
  sent = new Map();
  used = false;
  loseAck = false;
  loseSend = false;
  failPair = false;

  publish(id, kind, payload) { this.incoming.push({id, kind, payload: structuredClone(payload)}); }

  fetch = async (url, options) => {
    assert.match(url, /^\/api\/(pair|receive|send|ack)$/);
    assert.equal(options.method, 'POST');
    assert.equal(options.mode, 'same-origin');
    assert.equal(options.redirect, 'error');
    assert.equal(options.credentials, 'omit');
    // Preserve the same-origin Origin required by the public broker.
    assert.equal(options.referrerPolicy, 'same-origin');
    assert.equal(options.cache, 'no-store');
    const operation = url.slice('/api/'.length);
    const body = JSON.parse(options.body);
    this.requests.push({operation, body});
    let result;
    if (operation === 'pair') {
      assert.equal(options.headers.Authorization, undefined);
      assert.equal(body.code, 'pair-by-paste');
      if (this.used || this.failPair) {
        return new Response(JSON.stringify({error: {code: 'invalid_pairing'}}), {status: 400});
      }
      this.used = true;
      result = {session: this.session, token: this.token};
    } else {
      assert.equal(options.headers.Authorization, 'Bearer ' + this.token);
      assert.equal(body.session, this.session);
      if (operation === 'receive') result = {message: this.incoming[0] ?? null};
      if (operation === 'ack') {
        if (this.incoming[0]?.id === body.id) this.incoming.shift();
        result = {id: body.id, acknowledged: true};
        if (this.loseAck) { this.loseAck = false; throw new TypeError('Connection closed'); }
      }
      if (operation === 'send') {
        const previous = this.sent.get(body.id);
        if (previous) assert.deepEqual(body, previous);
        else this.sent.set(body.id, structuredClone(body));
        result = {id: body.id, acknowledged: false};
        if (this.loseSend) { this.loseSend = false; throw new TypeError('Connection closed'); }
      }
    }
    return new Response(JSON.stringify(result), {status: 200});
  };
}

function fixture() {
  const board = new MiroBoard('board-a');
  const storage = new BrowserStorage();
  const broker = new Broker();
  let nextId = 0;
  const open = (selected = board) => new HostedSession({board: selected,
    boardId: selected.boardId, storage, fetch: broker.fetch, insertScene, reviewScene,
    uuid: () => 'unique-' + ++nextId});
  return {board, storage, broker, open};
}

function publisher(board) {
  return Array.from(board.items.values()).find(item => item.content === '<p>Order publisher</p>');
}

// A lost scene ACK retains the scene before acknowledgement and is resumable.
{
  const {board, storage, broker, open} = fixture();
  let session = open();
  await session.pair('  pair-by-paste  ');
  assert.ok(Array.from(storage.data.values()).some(value => value.includes(broker.token)));
  assert.ok(!JSON.stringify(session.snapshot).includes(broker.token));
  broker.publish('initial-scene', 'diagram.scene.v1', scene);
  broker.loseAck = true;
  await assert.rejects(session.receive(), /connection was interrupted/i);
  assert.deepEqual(session.snapshot.scene, scene);
  assert.equal(session.snapshot.ackPending, true);
  assert.equal(board.items.size, 0);
  session = open();
  assert.equal(await session.receive(), 'idle');
  assert.equal(session.snapshot.ackPending, false);
  assert.equal(broker.requests.filter(request => request.operation === 'ack').length, 2);
  assert.deepEqual(await session.insert(), {nodes: 2, edges: 1});
  assert.equal(session.snapshot.baseline, true);
  assert.deepEqual(session.snapshot.report.changes, []);
  assert.deepEqual(session.snapshot.report.issues, []);
  await assert.rejects(open().insert(), /already has an insertion/i);
  assert.equal(board.items.size, 3);
  await assert.rejects(session.sendReview(), /inspect a supported board change/i);

  // Board movement is read through the owning SDK mapping; no panel auto-move.
  publisher(board).y += 40;
  const report = await session.inspect();
  assert.deepEqual(report.changes, [{op: 'move', id: 'publisher', dx: 0, dy: 30}]);
  assert.deepEqual(report.issues, []);
  broker.loseSend = true;
  await assert.rejects(session.sendReview(), /connection was interrupted/i);
  const pending = session.snapshot.edit;
  assert.equal(pending.delivery, 'pending');
  assert.equal(broker.sent.size, 1);
  // A restart and further board movement cannot alter an approved retry.
  publisher(board).y += 20;
  session = open();
  await session.sendReview();
  assert.equal(session.snapshot.edit.id, pending.id);
  assert.deepEqual(session.snapshot.edit.payload, report);
  assert.equal(session.snapshot.edit.delivery, 'sent');
  assert.equal(broker.sent.size, 1);
  assert.equal(broker.requests.filter(request => request.operation === 'send').length, 2);
  await session.sendReview();
  assert.equal(broker.requests.filter(request => request.operation === 'send').length, 2);

  // The source's result survives ACK loss, and is matched to the stable request.
  const applied = {request: pending.id, status: 'applied', sourceRevision: 'new-source-revision'};
  broker.publish('source-receipt', 'diagram.result.v1', applied);
  broker.loseAck = true;
  await assert.rejects(session.receive(), /connection was interrupted/i);
  assert.deepEqual(session.snapshot.edit.result, applied);
  session = open();
  assert.equal(await session.receive(), 'idle');
  assert.deepEqual(session.snapshot.edit.result, applied);
  assert.equal(session.snapshot.ackPending, false);
  const boardData = JSON.stringify({appData: [...board.appData],
    metadata: [...board.metadata].map(([id, values]) => [id, [...values]])});
  assert.ok(!boardData.includes(broker.token));
  assert.ok(!boardData.includes(broker.session));
  assert.ok(!JSON.stringify(session.snapshot).includes(broker.token));

  const other = open(new MiroBoard('board-b'));
  assert.equal(other.snapshot.paired, false);
  assert.equal(other.snapshot.scene, null);
  await assert.rejects(other.receive(), /pair this board/i);
  board.boardId = 'different-board';
  const count = broker.requests.length;
  await assert.rejects(session.receive(), /board changed/i);
  assert.equal(broker.requests.length, count);
}

// A changed inspection needs fresh human confirmation; unsupported edits block.
{
  const {board, broker, open} = fixture();
  const session = open();
  await session.pair('pair-by-paste');
  broker.publish('scene', 'diagram.scene.v1', scene);
  await session.receive();
  await session.insert();
  publisher(board).x += 16;
  await session.inspect();
  publisher(board).x += 16;
  await assert.rejects(session.sendReview(), /changed since inspection/i);
  assert.equal(session.snapshot.edit, null);
  assert.deepEqual(session.snapshot.report.changes, [{op: 'move', id: 'publisher', dx: 24, dy: 0}]);
  publisher(board).width += 10;
  await session.inspect();
  assert.ok(session.snapshot.report.issues.some(issue => issue.code === 'unsupported'));
  await assert.rejects(session.sendReview(), /supported board change/i);
  assert.equal(broker.sent.size, 0);
  publisher(board).width -= 10;
  await session.inspect();
  await session.sendReview();
  const request = session.snapshot.edit.id;
  broker.publish('rejection', 'diagram.result.v1', {request, status: 'rejected', reason: 'Source revision changed'});
  await session.receive();
  assert.deepEqual(session.snapshot.edit.result, {request, status: 'rejected', reason: 'Source revision changed'});
}

// Foreign results and unknown message kinds remain unacknowledged.
{
  const {broker, open} = fixture();
  const session = open();
  await session.pair('pair-by-paste');
  broker.publish('foreign-result', 'diagram.result.v1', {request: 'other-request', status: 'applied', sourceRevision: 'x'});
  await assert.rejects(session.receive(), /does not match/i);
  assert.equal(broker.incoming.length, 1);
  broker.incoming.length = 0;
  broker.publish('unknown', 'unknown-kind', {});
  await assert.rejects(session.receive(), /not acknowledged/i);
  assert.equal(broker.incoming.length, 1);
}

// An interrupted SDK insertion retains the board reservation and blocks retry.
{
  const {board, broker, open} = fixture();
  let session = open();
  await session.pair('pair-by-paste');
  broker.publish('scene', 'diagram.scene.v1', scene);
  await session.receive();
  const createShape = board.createShape.bind(board);
  let creations = 0;
  board.createShape = async properties => {
    if (++creations === 2) throw new Error('SDK connection interrupted');
    return createShape(properties);
  };
  await assert.rejects(session.insert(), /insertion stopped/i);
  assert.equal(board.items.size, 1);
  session = open();
  await session.inspect();
  assert.equal(session.snapshot.insertion, 'blocked');
  assert.ok(session.snapshot.report.issues.some(issue => issue.code === 'incomplete'));
  await assert.rejects(session.insert(), /interrupted insertion/i);
  assert.equal(creations, 2);
  assert.equal(board.items.size, 1);
  await assert.rejects(session.sendReview(), /clean baseline/i);
}

// Pairing and scene validation fail before insertion; no local scene fallback.
{
  const {board, broker, open} = fixture();
  const session = open();
  broker.failPair = true;
  await assert.rejects(session.pair('pair-by-paste'), /rejected or expired/i);
  assert.equal(session.snapshot.paired, false);
  broker.failPair = false;
  await session.pair('pair-by-paste');
  broker.publish('invalid-scene', 'diagram.scene.v1', {...scene, pointsToDp: 2});
  await assert.rejects(session.receive(), /expected a version 1/i);
  assert.equal(session.snapshot.scene, null);
  assert.equal(board.items.size, 0);
  assert.equal(broker.incoming.length, 1);
}

const appRoot = new URL('../examples/miro/hosted/', import.meta.url);
const [panel, index, module] = await Promise.all(['panel.html', 'index.html', 'session.mjs']
  .map(name => readFile(new URL(name, appRoot), 'utf8')));
assert.match(index, /openPanel\(\{url: '\/app\/panel\.html'\}\)/);
assert.match(panel, /id="code"[^>]*type="text"/);
assert.match(panel, /name="referrer" content="same-origin"/);
assert.match(panel, /id="approve" type="checkbox"/);
assert.doesNotMatch(module, /scene\.json|localStorage|\.setMetadata\(|\.setAppData\(/);
console.log('HOSTED_MIRO_PANEL_OK');
