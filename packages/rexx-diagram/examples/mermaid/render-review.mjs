#!/usr/bin/env node
/* Render matched cREXX and Mermaid examples at the same browser width. */
import { createRequire } from 'node:module';
import { copyFile, mkdir, readFile } from 'node:fs/promises';
import { constants } from 'node:fs';
import path from 'node:path';

const [prefix, chrome, crexxSvg, mermaidSvg, source, outputDir, blindDir, fixture] = process.argv.slice(2);
if (![prefix, chrome, crexxSvg, mermaidSvg, source, outputDir, blindDir].every(Boolean)) {
  console.error('Usage: node render-review.mjs NPM_PREFIX CHROME CREXX_SVG MERMAID_SVG REXX_INPUT OUTPUT_DIR BLIND_DIR [MERMAID_SOURCE]');
  process.exit(2);
}

const require = createRequire(path.join(prefix, 'package.json'));
const puppeteer = require('puppeteer');
const width = 920;
function parseRexx(text) {
  const participants = [], messages = [];
  let activations = false;
  for (const raw of text.split(/\r?\n/)) {
    const line = raw.trim();
    if (!line || line.startsWith('//') || line === 'sequence 1') continue;
    if (line === 'activations on' && !messages.length) {
      activations = true;
    } else if (line.startsWith('participant ') && !messages.length) {
      const [, id, ...label] = line.split(/\s+/);
      participants.push([id, label.join(' ')]);
    } else if (activations && (line.startsWith('call ') || line.startsWith('reply '))) {
      const [kind, , sender, receiver, ...label] = line.split(/\s+/);
      messages.push([kind, sender, receiver, label.join(' '),
        kind === 'call' ? ['open', receiver] : ['close', sender]]);
    } else {
      throw new Error(`Unsupported or out-of-order Rexx sequence line: ${line}`);
    }
  }
  return { participants, messages };
}

function parseMermaid(text) {
  const participants = [], messages = [];
  for (const raw of text.split(/\r?\n/)) {
    const line = raw.trim();
    if (!line || line === 'sequenceDiagram') continue;
    const actor = line.match(/^participant\s+([a-z][\w-]*)\s+as\s+(.+)$/i);
    if (actor) {
      if (messages.length) throw new Error(`Mermaid participant declared after messages: ${actor[1]}`);
      participants.push([actor[1], actor[2]]);
      continue;
    }
    const edge = line.match(/^([a-z][\w-]*)(->>\+|-->>-)([a-z][\w-]*):\s*(.+)$/i);
    if (!edge) throw new Error(`Unsupported Mermaid fixture line: ${line}`);
    const [, sender, arrow, receiver, label] = edge;
    const kind = arrow === '->>+' ? 'call' : 'reply';
    messages.push([kind, sender, receiver, label,
      kind === 'call' ? ['open', receiver] : ['close', sender]]);
  }
  return { participants, messages };
}

function sequenceLabels(sourceText, fixtureText) {
  const authored = parseRexx(sourceText);
  const baseline = parseMermaid(fixtureText);
  if (authored.participants.length !== 4 || authored.messages.length !== 10) {
    throw new Error('Expected four participants and ten source messages');
  }
  if (JSON.stringify(authored) !== JSON.stringify(baseline)) {
    throw new Error('Mermaid participant order, message direction/order, labels or activation marks differ from Rexx source');
  }
  return [...authored.participants.map(([, label]) => label), ...authored.messages.map(([, , , label]) => label)];
}

function flowchartLabels(sourceText, fixtureText) {
  // Compare the graph semantics expressed by this fixture's small Mermaid subset.
  const authored = [], baseline = [], labels = [];
  for (const raw of sourceText.split(/\r?\n/)) {
    const fields = raw.trim().split(/\s+/);
    const [kind, id] = fields;
    if (kind === 'container' || kind === 'node') {
      const shape = kind === 'container' ? 'frame' : fields[2];
      const label = fields.slice(kind === 'container' ? 3 : 4).join(' ');
      labels.push(label);
      authored.push([kind, id, label, shape]);
    } else if (kind === 'edge') {
      const [, , sender, , receiver] = fields;
      authored.push(['edge', sender, receiver]);
    } else if (kind === 'inside') {
      authored.push(['inside', id, fields[2]]);
    }
  }
  let frame = null;
  for (const line of fixtureText.split(/\r?\n/).map(line => line.trim())) {
    if (!line || line === 'flowchart LR') continue;
    if (line === 'end' && frame) {
      frame = null;
      continue;
    }
    const group = line.match(/^subgraph (\w+)\[([^\]]+)\]$/);
    const node = line.match(/^(\w+)\[(\(.+\)|[^()[\]]+)\]$/);
    const edge = line.match(/^(\w+) --> (\w+)$/);
    if (group && !frame) {
      frame = group[1];
      baseline.push(['container', frame, group[2], 'frame']);
    } else if (node) {
      const cylinder = node[2].startsWith('(');
      baseline.push(['node', node[1], cylinder ? node[2].slice(1, -1) : node[2], cylinder ? 'cylinder' : 'rectangle']);
      if (frame) baseline.push(['inside', node[1], frame]);
    } else if (edge) {
      baseline.push(['edge', edge[1], edge[2]]);
    } else {
      throw new Error(`Unsupported Mermaid Service record: ${line}`);
    }
  }
  const sorted = records => records.map(row => JSON.stringify(row)).sort().join('\n');
  if (frame || labels.length !== 7 || sorted(authored) !== sorted(baseline)) {
    throw new Error('Service node shapes, labels, frame membership or directed edges differ');
  }
  return labels;
}

const sourceText = await readFile(source, 'utf8');
const header = sourceText.trimStart().split(/\r?\n/, 1)[0].trim();
if (header !== 'sequence 1' && header !== 'diagram 1') throw new Error('Unknown diagram review format');
const kind = header === 'sequence 1' ? 'sequence' : 'flowchart';
const defaultFile = kind === 'sequence' ? 'service.mmd' : 'service-flowchart.mmd';
const fixtureText = await readFile(fixture ?? new URL(defaultFile, import.meta.url), 'utf8');
const expected = (kind === 'sequence' ? sequenceLabels : flowchartLabels)(sourceText, fixtureText).sort();

await mkdir(outputDir, { recursive: true });
await mkdir(blindDir, { recursive: true });
const browser = await puppeteer.launch({ executablePath: chrome, headless: true });
try {
  for (const [name, input, anonymous] of [
    [`crexx-${kind}`, crexxSvg, 'panel-one.png'],
    [`mermaid-${kind}`, mermaidSvg, 'panel-two.png'],
  ]) {
    const page = await browser.newPage();
    try {
      await page.setViewport({ width, height: 1000, deviceScaleFactor: 1 });
      const svg = (await readFile(input, 'utf8')).replace(/^<\?xml[^>]*>\s*/, '');
      await page.setContent(`<!doctype html><html><head><style>
        html,body{margin:0;background:white}
        body>svg{display:block;width:${width}px!important;height:auto!important;max-width:none!important}
      </style></head><body>${svg}</body></html>`);
      const report = await page.evaluate(async (kind) => {
        await document.fonts.ready;
        const svg = document.querySelector('body > svg');
        const viewport = svg.getBoundingClientRect();
        const readings = [...svg.querySelectorAll('text')].filter(text => text.textContent.trim()).map(text => {
          const box = text.getBoundingClientRect();
          const matrix = text.getScreenCTM();
          return {
            label: text.textContent.trim(),
            fontPx: Number.parseFloat(getComputedStyle(text).fontSize) * Math.hypot(matrix.a, matrix.b),
            fits: box.left >= viewport.left - 0.5 && box.top >= viewport.top - 0.5 &&
              box.right <= viewport.right + 0.5 && box.bottom <= viewport.bottom + 0.5,
          };
        });
        const count = selector => svg.querySelectorAll(selector).length;
        const graphEdges = count('path[data-id][marker-end]:not(.messageLine0):not(.messageLine1)');
        const bars = [...svg.querySelectorAll('rect[data-box-id],rect[class^="activation"]')];
        const barBounds = bars.map(bar => bar.getBoundingClientRect());
        const messages = svg.querySelectorAll('g[data-span-id] > text, text.messageText');
        const crowdedLabels = [];
        for (const message of messages) {
          const box = message.getBoundingClientRect();
          if (barBounds.some(bar => box.left < bar.right && bar.left < box.right &&
              box.top < bar.bottom && bar.top < box.bottom)) {
            crowdedLabels.push(message.textContent.trim());
          }
        }
        const counts = {
          graphEdges,
          messages: kind === 'sequence' ? count('g[data-span-id]:not([data-span-id^="lifeline-"]),.messageLine0,.messageLine1') : 0,
          lifelines: count('g[data-span-id^="lifeline-"],line.actor-line'),
          activations: bars.length
        };
        return { width: viewport.width, height: viewport.height, readings, counts, crowdedLabels };
      }, kind);
      if (Math.abs(report.width - width) > 0.01) throw new Error(`${name}: SVG did not fit ${width}px width`);
      if (JSON.stringify(report.readings.map(item => item.label).sort()) !== JSON.stringify(expected)) {
        throw new Error(`${name}: rendered labels differ from the authored ${kind}`);
      }
      if (report.readings.some(item => !item.fits)) throw new Error(`${name}: text extends beyond the SVG viewport`);
      const expectedCounts = kind === 'sequence'
        ? {graphEdges: 0, messages: 10, lifelines: 4, activations: 5}
        : {graphEdges: 6, messages: 0, lifelines: 0, activations: 0};
      if (Object.entries(expectedCounts).some(([key, value]) => report.counts[key] !== value)) {
        throw new Error(`${name}: unexpected rendered elements ${JSON.stringify(report.counts)}`);
      }
      const height = Math.ceil(report.height);
      await page.setViewport({ width, height, deviceScaleFactor: 1 });
      const output = path.join(outputDir, `${name}.png`);
      await page.screenshot({ path: output, type: 'png', captureBeyondViewport: false });
      // A new review gets a fresh directory so a reader can keep its exact images.
      await copyFile(output, path.join(blindDir, anonymous), constants.COPYFILE_EXCL);
      console.log(JSON.stringify({ name, width, height, labels: report.readings.length,
        minLabelCssPx: Math.min(...report.readings.map(item => item.fontPx)), textFits: true,
        counts: report.counts, messageLabelsOverActivationBoxes: report.crowdedLabels }));
    } finally {
      await page.close();
    }
  }
} finally {
  await browser.close();
}
