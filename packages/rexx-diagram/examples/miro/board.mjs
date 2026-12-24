const storageKey = 'crexx-diagram';
const boardDataLimit = 30_000;
const itemDataLimit = 6_000;
const epsilon = 0.00001;
const insertionTolerance = 1;
const activeInsertions = new WeakSet();
const htmlEntities = {amp: '&', lt: '<', gt: '>', quot: '"', apos: "'", nbsp: ' '};

function identity(scene) {
  const {version, view, revision, sourceRevision} = scene;
  return {version, view, revision, sourceRevision};
}

function sameScene(record, scene) {
  return record?.version === scene.version && record.view === scene.view &&
    record.revision === scene.revision && record.sourceRevision === scene.sourceRevision;
}

function nonempty(value) {
  return typeof value === 'string' && value.length > 0;
}

function fraction(value) {
  return Number.isFinite(value) && value >= 0 && value <= 1;
}

function escapeCaption(label) {
  return label.replace(/[&<>]/g, character => ({'&': '&amp;', '<': '&lt;', '>': '&gt;'}[character]));
}

function shapeContent(label) {
  return `<p>${escapeCaption(label).replace(/\r\n?|\n/g, '<br>')}</p>`;
}

function checkScene(scene) {
  if (scene?.version !== 1 || ![scene.view, scene.revision, scene.sourceRevision].every(nonempty) ||
      scene.pointsToDp !== 4 / 3 || !Array.isArray(scene.nodes) || !scene.nodes.length ||
      !Array.isArray(scene.edges)) {
    throw new Error('Expected a version 1 cREXX Miro scene.');
  }

  const ids = new Set();
  for (const node of scene.nodes) {
    if (!nonempty(node?.id) || ids.has(node.id) || typeof node.label !== 'string' ||
        ![node.x, node.y, node.width, node.height].every(Number.isFinite) ||
        node.width <= 0 || node.height <= 0 || shapeContent(node.label).length >= 6000) {
      throw new Error(`Invalid shape in the scene (${node?.id ?? 'no ID'}).`);
    }
    ids.add(node.id);
  }
  const nodeIds = new Set(ids);
  for (const edge of scene.edges) {
    if (!nonempty(edge?.id) || ids.has(edge.id) || typeof edge.label !== 'string' ||
        !nodeIds.has(edge.source) || !nodeIds.has(edge.target) ||
        !['straight', 'elbowed'].includes(edge.shape) ||
        ![edge.start?.x, edge.start?.y, edge.end?.x, edge.end?.y].every(fraction)) {
      throw new Error(`Invalid connector in the scene (${edge?.id ?? 'no ID'}).`);
    }
    ids.add(edge.id);
  }
}

function checkStorageSize(value, limit, description) {
  if (new TextEncoder().encode(JSON.stringify({[storageKey]: value})).length > limit) {
    throw new Error(`${description} exceeds Miro's metadata storage limit.`);
  }
}

function plainCaption(content) {
  const normalized = content.replace(/\r\n?/g, '\n')
    // Miro can wrap ordinary edited text in a span carrying its default text color.
    .replace(/<span\s+style=(["'])\s*color\s*:\s*(?:#1a1a1a|rgb\(\s*26\s*,\s*26\s*,\s*26\s*\))\s*;?\s*\1\s*>/gi, '<span>')
    .replace(/<\/p>\s*<p>/gi, '\n')
    .replace(/<\/?(?:p|span)>/gi, '');
  if (/^<br\s*\/?\s*>$/i.test(normalized)) return '';
  const withBreaks = normalized.replace(/<br\s*\/?\s*>/gi, '\n');
  if (/<[a-z!/]/i.test(withBreaks)) return null;

  let unknownEntity = false;
  const label = withBreaks.replace(/&([a-z][a-z\d]*|#\d+|#x[\da-f]+);/gi, (entity, name) => {
    if (Object.hasOwn(htmlEntities, name)) return htmlEntities[name];
    if (name.startsWith('#')) {
      const code = name[1].toLowerCase() === 'x' ? Number(`0x${name.slice(2)}`) : Number(name.slice(1));
      if (code > 0 && code <= 0x10ffff && (code < 0xd800 || code > 0xdfff)) {
        return String.fromCodePoint(code);
      }
    }
    unknownEntity = true;
    return entity;
  });
  return unknownEntity ? null : label;
}

function endpoint(point) {
  const snapPositions = {top: [0.5, 0], bottom: [0.5, 1], left: [0, 0.5], right: [1, 0.5]};
  const coordinates = point?.position ? [point.position.x, point.position.y] : snapPositions[point?.snapTo];
  return {item: point?.item ?? null, coordinates: coordinates ?? null};
}

function snapshot(item) {
  const shared = {
    shape: item.shape,
    parent: item.parentId === 'null' ? null : item.parentId ?? null,
    group: item.groupId ?? null,
    relativeTo: item.relativeTo ?? 'canvas_center',
    origin: item.origin ?? 'center',
    style: JSON.stringify(Object.entries(item.style ?? {}).sort(([a], [b]) => a.localeCompare(b))),
    link: item.linkedTo ?? null,
  };
  if (item.type === 'shape') {
    return {...shared, x: item.x, y: item.y, width: item.width, height: item.height,
      rotation: item.rotation ?? 0, caption: item.content ?? ''};
  }
  const captions = item.captions ?? [];
  return {...shared, start: endpoint(item.start), end: endpoint(item.end),
    count: captions.length, caption: captions[0]?.content ?? '',
    position: captions[0]?.position ?? 0.5, alignment: captions[0]?.textAlignVertical ?? 'middle'};
}

async function remember(board, item, entry, scene) {
  const normalized = await board.getById(item.id);
  if (normalized.id !== item.id || normalized.type !== item.type) {
    throw new Error(`Could not read back the new item for ${entry.id}.`);
  }
  const tag = {...identity(scene), localId: entry.id, itemId: item.id,
    kind: item.type, base: snapshot(normalized)};
  checkStorageSize(tag, itemDataLimit, `Item ${entry.id}`);
  await board.setMetadata(normalized, storageKey, tag);
  return tag.base;
}

function nearInsertedEndpoint(current, expected, shape) {
  const coords = current.coordinates;
  return current.item === expected.item && coords &&
    Math.abs(coords[0] - expected.position.x) * shape.width <= insertionTolerance &&
    Math.abs(coords[1] - expected.position.y) * shape.height <= insertionTolerance;
}

export async function insertScene(board, scene) {
  checkScene(scene);
  if (activeInsertions.has(board)) throw new Error('An insertion is already running on this board.');
  activeInsertions.add(board);
  try {
    const existing = await board.getAppData(storageKey);
    if (existing) {
      throw new Error(existing.status === 'pending'
        ? 'An insertion is in progress or was interrupted. Use a fresh board for another insertion.'
        : 'This board already has a tracked diagram. Use a fresh board for another insertion.');
    }
    const token = globalThis.crypto?.randomUUID?.() ?? `${Date.now()}-${Math.random()}`;
    const reservation = {...identity(scene), status: 'pending', token};
    const complete = {...identity(scene), status: 'complete'};
    // Preflight with the size of Miro's documented numeric item IDs.
    const estimate = Array(scene.nodes.length + scene.edges.length).fill('00000000000000000000');
    checkStorageSize({...complete, itemIds: estimate}, boardDataLimit, 'The diagram');
    await board.setAppData(storageKey, reservation);

    async function confirmReservation() {
      const saved = await board.getAppData(storageKey);
      if (saved?.token !== token) throw new Error('Another insertion changed the board reservation.');
    }

    try {
      await confirmReservation();
      const shapes = new Map();
      const itemIds = [];
      for (const node of scene.nodes) {
        const item = await board.createShape({shape: 'rectangle', content: shapeContent(node.label),
          x: node.x, y: node.y, width: node.width, height: node.height,
          style: {borderColor: '#30384c', fillColor: '#f6f8fc'}});
        const base = await remember(board, item, node, scene);
        if (base.shape !== 'rectangle' || base.parent || base.group || base.relativeTo !== 'canvas_center') {
          throw new Error(`Miro did not create ${node.id} as a top-level rectangle.`);
        }
        if (!['x', 'y', 'width', 'height'].every(key => Math.abs(base[key] - node[key]) <= insertionTolerance)) {
          throw new Error(`Miro changed the geometry of ${node.id} by more than one dp.`);
        }
        shapes.set(node.id, {item: item.id, width: base.width, height: base.height});
        itemIds.push(item.id);
      }
      for (const edge of scene.edges) {
        const source = shapes.get(edge.source);
        const target = shapes.get(edge.target);
        const start = {item: source.item, position: edge.start};
        const end = {item: target.item, position: edge.end};
        const item = await board.createConnector({shape: edge.shape, start, end,
          style: {endStrokeCap: 'filled_triangle', textOrientation: 'horizontal'},
          captions: edge.label ? [{content: escapeCaption(edge.label), position: 0.5}] : []});
        const base = await remember(board, item, edge, scene);
        if (base.shape !== edge.shape || !nearInsertedEndpoint(base.start, start, source) ||
            !nearInsertedEndpoint(base.end, end, target)) {
          throw new Error(`Miro changed the routing style or attachment points for ${edge.id}.`);
        }
        itemIds.push(item.id);
      }

      const record = {...complete, itemIds};
      checkStorageSize(record, boardDataLimit, 'The diagram');
      await confirmReservation();
      await board.setAppData(storageKey, record);
      return {nodes: scene.nodes.length, edges: scene.edges.length};
    } catch (error) {
      throw new Error(`Insertion stopped. Some items may already exist. ${error.message}`, {cause: error});
    }
  } finally {
    activeInsertions.delete(board);
  }
}

function near(a, b) {
  return Math.abs(a - b) <= epsilon;
}

function sameAttachment(first, second) {
  if (!first.coordinates || !second.coordinates) return first.coordinates === second.coordinates;
  return first.coordinates.every((coordinate, index) => near(coordinate, second.coordinates[index]));
}

export async function reviewScene(board, scene) {
  checkScene(scene);
  const {view, revision, sourceRevision} = scene;
  const report = {view, revision, sourceRevision, changes: [], issues: []};
  const issue = (code, message, id) => report.issues.push(id === undefined ? {code, message} : {code, id, message});
  const record = await board.getAppData(storageKey);
  if (!record) {
    issue('absent', 'Insert the diagram on this board before collecting a review.');
    return report;
  }
  if (!sameScene(record, scene)) {
    issue('scene-mismatch', 'The tracked diagram on this board belongs to a different scene or revision.');
    return report;
  }
  const entries = [...scene.nodes, ...scene.edges];
  if (record.status !== 'complete' || !Array.isArray(record.itemIds) ||
      record.itemIds.length !== entries.length || !record.itemIds.every(nonempty) ||
      new Set(record.itemIds).size !== entries.length) {
    issue('incomplete', 'This board has no completed insertion for this scene.');
    return report;
  }

  const originals = new Map(entries.map(({id}, index) => [id, record.itemIds[index]]));
  const originalIds = new Set(originals.values());
  const verifiedShapes = new Set();
  for (const [index, entry] of entries.entries()) {
    const itemId = record.itemIds[index];
    const kind = index < scene.nodes.length ? 'shape' : 'connector';
    let item;
    try {
      item = await board.getById(itemId);
    } catch (error) {
      const missing = /cannot find|not found|does not exist/i.test(error.message);
      issue(missing ? 'missing' : 'unreadable', error.message, entry.id);
      continue;
    }
    if (!item) {
      issue('missing', 'The original board item is missing.', entry.id);
      continue;
    }
    try {
      const tag = item.type === kind ? await board.getMetadata(item, storageKey) : undefined;
      if (!sameScene(tag, scene) || tag.localId !== entry.id || tag.itemId !== itemId ||
          item.id !== itemId || tag.kind !== kind || !tag.base) {
        issue('rebound', 'The item no longer matches its original identity and metadata.', entry.id);
        continue;
      }
      const {base} = tag;
      const current = snapshot(item);
      const changes = [];
      if (kind === 'shape') {
        verifiedShapes.add(itemId);
        if (![current.x, current.y].every(Number.isFinite) || !near(current.rotation, base.rotation) ||
            !near(current.width, base.width) || !near(current.height, base.height)) {
          issue('unsupported', 'The shape was resized or rotated, or has unreadable coordinates.', entry.id);
          continue;
        }
        const dx = near(current.x, base.x) ? 0 : (current.x - base.x) / scene.pointsToDp;
        const dy = near(current.y, base.y) ? 0 : (current.y - base.y) / scene.pointsToDp;
        if (dx || dy) changes.push({op: 'move', id: entry.id, dx, dy});
      } else {
        if (current.start.item !== originals.get(entry.source) || current.end.item !== originals.get(entry.target) ||
            !verifiedShapes.has(current.start.item) || !verifiedShapes.has(current.end.item)) {
          issue('rebound', 'The connector no longer joins the original verified shapes.', entry.id);
          continue;
        }
        if (!sameAttachment(current.start, base.start) || !sameAttachment(current.end, base.end) ||
            current.count > 1 || !near(current.position, base.position) || current.alignment !== base.alignment) {
          issue('unsupported', 'The connector attachments, caption count or caption placement changed.', entry.id);
          continue;
        }
      }
      if (['shape', 'style', 'parent', 'group', 'relativeTo', 'origin', 'link'].some(key => current[key] !== base[key])) {
        issue('unsupported', 'The item type, style, grouping, parent or link changed.', entry.id);
        continue;
      }
      if (current.caption !== base.caption) {
        const before = plainCaption(base.caption);
        const label = plainCaption(current.caption);
        if (before === null || label === null) {
          issue('unsupported', 'The caption contains formatting that cannot be represented as plain text.', entry.id);
          continue;
        }
        if (label !== before) changes.push({op: 'caption', id: entry.id, label});
      }
      report.changes.push(...changes);
    } catch (error) {
      issue('unreadable', error.message, entry.id);
    }
  }

  // Duplicating a Miro item also duplicates its metadata. Only the recorded ID is original.
  try {
    const items = await board.get({type: ['shape', 'connector']});
    for (const item of items) {
      if (originalIds.has(item.id)) continue;
      const tag = await board.getMetadata(item, storageKey);
      if (sameScene(tag, scene) && originals.has(tag.localId)) {
        issue('copy', `Extra board item ${item.id} carries this diagram's metadata.`, tag.localId);
      }
    }
  } catch (error) {
    issue('unreadable', `Could not finish checking for copies. ${error.message}`);
  }
  return report;
}
