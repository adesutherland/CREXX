// Session credentials live only in this origin's sessionStorage, scoped to the
// current Miro board and browser tab. They never enter URLs or Miro metadata.
const storagePrefix = 'crexx-diagram-hosted-v1:';
const responseLimit = 2 * 1024 * 1024;
const copy = value => JSON.parse(JSON.stringify(value));
const text = value => typeof value === 'string' && value.length > 0;
const same = (first, second) => JSON.stringify(first) === JSON.stringify(second);

function fail(message) { throw new Error(message); }

function validReport(report, scene) {
  return report && report.view === scene.view && report.revision === scene.revision &&
    report.sourceRevision === scene.sourceRevision && Array.isArray(report.changes) &&
    Array.isArray(report.issues);
}

function clean(report) { return report.changes.length === 0 && report.issues.length === 0; }

export class HostedSession {
  #state;
  #busy = false;

  constructor({board, boardId, storage, fetch: fetcher, insertScene, reviewScene, uuid, locks}) {
    if (!board || !text(boardId) || !storage || !fetcher || !insertScene || !reviewScene || !uuid) {
      fail('The board and private browser session must be available before pairing.');
    }
    Object.assign(this, {board, boardId, storage, fetcher, insertScene, reviewScene, uuid, locks});
    this.key = storagePrefix + encodeURIComponent(boardId);
    try {
      const probe = this.key + ':probe';
      storage.setItem(probe, '1');
      storage.removeItem(probe);
    } catch {
      fail('Private browser session storage is unavailable. Allow storage for this app before pairing.');
    }
    this.#restore();
  }

  #restore() {
    let saved;
    try { saved = this.storage.getItem(this.key); } catch {
      fail('Could not read this board’s private browser session.');
    }
    if (!saved) {
      this.#state = {version: 1, boardId: this.boardId, connection: null, scene: null,
        insertion: 'absent', baseline: false, report: null, edit: null, pendingAck: null};
      return;
    }
    try {
      const state = JSON.parse(saved);
      if (state.version !== 1 || state.boardId !== this.boardId ||
          !text(state.connection?.session) || !text(state.connection?.token)) throw new Error();
      this.#state = state;
    } catch {
      fail('This board’s saved browser session is invalid. Use a fresh board and a new pairing code.');
    }
  }

  #save(next) {
    try { this.storage.setItem(this.key, JSON.stringify(next)); } catch {
      fail('Could not retain this board’s private session. Free browser session storage, then retry.');
    }
    this.#state = next;
  }

  get snapshot() {
    const {scene, insertion, baseline, report, edit, pendingAck} = this.#state;
    return copy({boardId: this.boardId, paired: Boolean(this.#state.connection),
      scene: scene?.payload ?? null, insertion, baseline, report, edit,
      ackPending: Boolean(pendingAck)});
  }

  async #exclusive(action) {
    if (this.#busy) fail('Another panel action is still running.');
    this.#busy = true;
    const run = async () => {
      this.#restore();
      const info = await this.board.getInfo();
      if (info?.id !== this.boardId) fail('The board changed. Reopen the app on the paired board.');
      return action();
    };
    try {
      return this.locks ? await this.locks.request(storagePrefix + this.boardId, run) : await run();
    } finally { this.#busy = false; }
  }

  async #request(operation, body, authenticated = true) {
    const headers = {'Content-Type': 'application/json'};
    if (authenticated) {
      if (!this.#state.connection) fail('Pair this board before receiving or sending.');
      headers.Authorization = 'Bearer ' + this.#state.connection.token;
    }
    const controller = new AbortController();
    const timeout = setTimeout(() => controller.abort(), 12_000);
    let response;
    let raw;
    try {
      response = await this.fetcher('/api/' + operation, {method: 'POST', headers,
        body: JSON.stringify(body), mode: 'same-origin', credentials: 'omit', cache: 'no-store', redirect: 'error',
        referrerPolicy: 'same-origin', signal: controller.signal});
      raw = await response.text();
    } catch {
      fail(operation === 'pair'
        ? 'Pairing was interrupted. The code may have been used; ask the source operator for a new session code.'
        : 'The connection was interrupted. Your saved scene and proposal are retained; retry this action.');
    } finally { clearTimeout(timeout); }
    if (raw.length > responseLimit) fail('The broker response exceeds the panel limit.');
    let result;
    try { result = JSON.parse(raw); } catch { fail('The broker returned an unreadable response.'); }
    if (!result || typeof result !== 'object' || Array.isArray(result)) fail('The broker returned an invalid response.');
    if (!response.ok) {
      if (operation === 'pair') fail('The pairing code was rejected or expired. Ask the source operator for a new session code.');
      if ([401, 403, 404, 410].includes(response.status)) fail('The broker session is unavailable or expired. Ask the source operator to check the session.');
      fail(`The broker rejected this action (HTTP ${response.status}). The saved proposal is retained.`);
    }
    return result;
  }

  async pair(code) {
    return this.#exclusive(async () => {
      if (this.#state.connection) fail('This board is already paired.');
      code = code.trim();
      if (!code || code.length > 128) fail('Paste the one-time pairing code from the source operator.');
      const connection = await this.#request('pair', {code}, false);
      if (!text(connection.session) || !text(connection.token) ||
          !/^[\x21-\x7e]+$/.test(connection.token)) fail('The broker returned invalid session credentials.');
      this.#save({...this.#state, connection: {session: connection.session, token: connection.token}});
      return this.snapshot;
    });
  }

  async #ack() {
    if (!this.#state.pendingAck) return;
    const id = this.#state.pendingAck;
    const response = await this.#request('ack', {session: this.#state.connection.session, id});
    if (response.id !== id || response.acknowledged !== true) fail('The broker did not confirm acknowledgement. Retry receiving.');
    this.#save({...this.#state, pendingAck: null});
  }

  async receive() {
    return this.#exclusive(async () => {
      await this.#ack();
      const response = await this.#request('receive', {session: this.#state.connection?.session});
      const message = response.message;
      if (message === null) return 'idle';
      if (!text(message?.id) || !text(message?.kind) || !Object.hasOwn(message, 'payload')) {
        fail('The broker returned an invalid message envelope.');
      }
      if (message.kind === 'diagram.scene.v1') {
        if (this.#state.scene) {
          if (!same(this.#state.scene, message)) fail('This board already has a different paired scene. Start another trial on a fresh board.');
        } else {
          // The owning board reader validates the scene without inserting items.
          const report = await this.reviewScene(this.board, message.payload);
          this.#save({...this.#state, scene: message, report,
            insertion: this.#insertion(report), baseline: clean(report), pendingAck: message.id});
        }
      } else if (message.kind === 'diagram.result.v1') {
        const result = message.payload;
        const edit = this.#state.edit;
        if (!edit || result?.request !== edit.id ||
            !['applied', 'rejected'].includes(result.status) ||
            (result.status === 'applied' ? !text(result.sourceRevision) : !text(result.reason))) {
          fail('The application result does not match this panel’s proposal.');
        }
        if (edit.result && (!same(edit.result, result) || edit.resultMessage !== message.id)) {
          fail('The source returned a conflicting application result.');
        }
        this.#save({...this.#state, edit: {...edit, delivery: 'sent', result, resultMessage: message.id},
          pendingAck: message.id});
      } else {
        fail('Expected a diagram scene or application result. This message was not acknowledged.');
      }
      // Retain the accepted payload/result before ACK, including on a lost ACK.
      if (!this.#state.pendingAck) this.#save({...this.#state, pendingAck: message.id});
      await this.#ack();
      return message.kind;
    });
  }

  #insertion(report) {
    if (report.issues.some(issue => issue.code === 'absent')) return 'absent';
    if (report.issues.some(issue => ['incomplete', 'scene-mismatch'].includes(issue.code))) return 'blocked';
    return 'complete';
  }

  #scene() {
    if (!this.#state.scene) fail('Receive a scene from the paired source first.');
    return this.#state.scene.payload;
  }

  async insert() {
    return this.#exclusive(async () => {
      const scene = this.#scene();
      if (this.#state.insertion !== 'absent') fail('This board already has an insertion or an interrupted insertion. Inspect it before continuing.');
      this.#save({...this.#state, insertion: 'pending'});
      const inserted = await this.insertScene(this.board, scene);
      const report = await this.reviewScene(this.board, scene);
      this.#save({...this.#state, insertion: this.#insertion(report), baseline: clean(report), report});
      if (!clean(report)) fail('Insertion finished, but the initial review is not clean. Inspect the issues before editing.');
      return inserted;
    });
  }

  async inspect() {
    return this.#exclusive(async () => {
      if (this.#state.edit) fail('The proposal is frozen for delivery. Check its application result.');
      const report = await this.reviewScene(this.board, this.#scene());
      this.#save({...this.#state, report, insertion: this.#insertion(report),
        baseline: this.#state.baseline || clean(report)});
      return copy(report);
    });
  }

  async sendReview() {
    return this.#exclusive(async () => {
      let edit = this.#state.edit;
      if (edit?.result || edit?.delivery === 'sent') return this.snapshot;
      if (!edit) {
        const scene = this.#scene();
        const report = this.#state.report;
        if (!this.#state.baseline || !validReport(report, scene) || report.issues.length || !report.changes.length) {
          fail('Check a clean baseline, then inspect a supported board change before sending.');
        }
        const current = await this.reviewScene(this.board, scene);
        if (!same(current, report)) {
          this.#save({...this.#state, report: current, insertion: this.#insertion(current)});
          fail('The board changed since inspection. Review the current proposal and confirm it again.');
        }
        edit = {id: 'miro-edit-' + this.uuid(), payload: copy(report), delivery: 'pending', result: null};
        this.#save({...this.#state, edit});
      }
      const response = await this.#request('send', {session: this.#state.connection.session,
        id: edit.id, kind: 'diagram.edit.v1', payload: edit.payload});
      if (response.id !== edit.id) fail('The broker did not confirm this proposal. Retry the same proposal.');
      this.#save({...this.#state, edit: {...edit, delivery: 'sent'}});
      return this.snapshot;
    });
  }
}

export async function mountPanel({board = window.miro?.board, storage = window.sessionStorage,
  fetch: fetcher = window.fetch.bind(window), insertScene, reviewScene} = {}) {
  const element = id => document.getElementById(id);
  const status = element('status');
  if (window.parent === window) fail('Open this app from the toolbar on your Miro board.');
  if (!board) fail('The Miro Web SDK did not load. Reopen the app from the board toolbar.');
  const {id: boardId} = await board.getInfo();
  const session = new HostedSession({board, boardId, storage, fetch: fetcher, insertScene,
    reviewScene, uuid: () => window.crypto.randomUUID(), locks: navigator.locks});
  let busy = false;

  function render() {
    const state = session.snapshot;
    const report = state.edit?.payload ?? state.report;
    const canSend = state.baseline && report?.changes.length > 0 && report.issues.length === 0;
    element('pair-form').hidden = state.paired;
    element('connection').hidden = !state.paired;
    element('code').disabled = busy || state.paired;
    element('pair').disabled = busy || state.paired;
    element('receive').disabled = busy || !state.paired;
    element('receive').textContent = state.edit ? 'Check application result' : state.scene ? 'Check messages / reconnect' : 'Receive scene';
    element('insert').disabled = busy || !state.scene || state.insertion !== 'absent';
    element('review').disabled = busy || !state.scene || Boolean(state.edit);
    element('scene').textContent = state.scene
      ? `${state.scene.view} · ${state.scene.nodes.length} shapes · ${state.scene.edges.length} connectors\nSource revision: ${state.scene.sourceRevision}`
      : 'The paired source supplies the diagram.';
    element('baseline').textContent = state.baseline
      ? 'Clean baseline verified: no changes and no issues.'
      : state.insertion === 'blocked' || state.insertion === 'pending'
        ? 'Insertion is incomplete or blocked. Inspect the board; do not insert again.'
        : 'Baseline has not been checked. Insert, then inspect before editing.';
    element('proposal-summary').textContent = report
      ? `${report.changes.length} proposed changes · ${report.issues.length} issues`
      : 'No proposal collected.';
    for (const [id, entries, describe] of [
      ['changes', report?.changes ?? [], change => change.op === 'move'
        ? `${change.id}: move by x ${change.dx} pt, y ${change.dy} pt`
        : `${change.id}: caption → ${change.label}`],
      ['issues', report?.issues ?? [], issue => `${issue.id ? issue.id + ': ' : ''}${issue.code} — ${issue.message}`],
    ]) {
      const list = element(id);
      list.replaceChildren(...entries.map(entry => {
        const item = document.createElement('li');
        item.textContent = describe(entry);
        return item;
      }));
      list.hidden = entries.length === 0;
    }
    element('report-details').hidden = !report;
    element('report').textContent = report ? JSON.stringify(report, null, 2) : '';
    element('approve').disabled = busy || !canSend || Boolean(state.edit);
    element('send').disabled = busy || (state.edit
      ? state.edit.delivery !== 'pending' || Boolean(state.edit.result)
      : !canSend || !element('approve').checked);
    element('send').textContent = state.edit?.delivery === 'pending' ? 'Retry the same proposal' : 'Send proposal to source';
    element('delivery').textContent = !state.edit ? 'No proposal sent.'
      : state.edit.result ? state.edit.result.status === 'applied'
        ? 'Applied by the source. The source operator can redraw the updated diagram.'
        : 'Rejected by the source. The source was not changed by this proposal.'
      : state.edit.delivery === 'sent' ? 'Proposal delivered. Waiting for the local source client to handle it.'
      : 'Delivery is unconfirmed. Retry keeps the exact proposal and request ID.';
    element('result').hidden = !state.edit;
    element('result').textContent = state.edit ? JSON.stringify({request: state.edit.id,
      ...(state.edit.result ?? {status: state.edit.delivery === 'sent' ? 'awaiting application result' : 'delivery unconfirmed'})}, null, 2) : '';
  }

  async function run(action, progress) {
    if (busy) return;
    busy = true;
    status.textContent = progress;
    render();
    try { status.textContent = await action(); } catch (error) { status.textContent = error.message; }
    finally { busy = false; render(); }
  }

  element('pair-form').addEventListener('submit', event => {
    event.preventDefault();
    const code = element('code').value;
    element('code').value = '';
    run(async () => { await session.pair(code); return 'Paired. Receive the scene from the local source.'; }, 'Pairing this board…');
  });
  element('receive').addEventListener('click', () => run(async () => {
    const kind = await session.receive();
    return kind === 'diagram.scene.v1' ? 'Scene received. Insert once, then verify the clean baseline.'
      : kind === 'diagram.result.v1' ? 'Application result received from the local source.'
      : session.snapshot.edit?.result ? 'The saved application result is shown below.'
      : 'No new message yet. The local source client may still be preparing or handling the proposal.';
  }, 'Checking the paired source…'));
  element('insert').addEventListener('click', () => run(async () => {
    element('approve').checked = false;
    const result = await session.insert();
    return `Inserted ${result.nodes} shapes and ${result.edges} connectors. Clean baseline verified. Move a shape on the board, then inspect it.`;
  }, 'Inserting and checking the baseline…'));
  element('review').addEventListener('click', () => run(async () => {
    element('approve').checked = false;
    const report = await session.inspect();
    return clean(report) ? 'Clean board: no changes and no issues. Drag a shape on the board, then inspect again.'
      : report.issues.length ? 'Resolve all listed issues before sending a proposal.'
      : 'Review the proposed changes and their source IDs before sending.';
  }, 'Reading original board items…'));
  element('approve').addEventListener('change', render);
  element('send').addEventListener('click', () => run(async () => {
    if (!session.snapshot.edit && !element('approve').checked) fail('Confirm the displayed proposal before sending.');
    element('approve').checked = false;
    await session.sendReview();
    return 'Proposal delivered. Check the application result after the local source client handles it.';
  }, 'Sending the exact reviewed proposal…'));

  render();
  if (session.snapshot.scene && !session.snapshot.edit) {
    await run(async () => {
      await session.inspect();
      return 'Restored this board’s private session. Inspect the displayed state before continuing.';
    }, 'Restoring the board review…');
  } else {
    status.textContent = session.snapshot.paired ? 'Restored this board’s private session.' : 'Ready. Paste the one-time code from the local source operator.';
  }
  return session;
}

if (typeof window !== 'undefined' && typeof document !== 'undefined') {
  // The broker serves the unchanged owning board module at this app-relative URL.
  import('./board.mjs').then(api => mountPanel(api)).catch(() => {
    document.getElementById('status').textContent = 'Could not initialize the Miro review panel. Reopen it from the board toolbar and allow private browser session storage for this app.';
  });
}
