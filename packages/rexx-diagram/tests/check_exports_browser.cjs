// Exercise the local Canvas export through real browser pointer events.
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const { pathToFileURL } = require("node:url");
const { chromium } = require("playwright");

async function canvasBox(page, canvas) {
    await page.waitForFunction(() => {
        const element = document.querySelector("canvas[data-ready='true']");
        if (!element) return false;
        const { width, height } = element.getBoundingClientRect();
        return element.width === Math.round(width * devicePixelRatio)
            && element.height === Math.round(height * devicePixelRatio);
    });
    const box = await canvas.boundingBox();
    assert.ok(box, "Canvas must be visible");
    return box;
}

async function svgScreenshot(context, view, publicationWidth) {
    const page = await context.newPage();
    const svg = fs.readFileSync(view.svg, "utf8");
    await page.setContent(`<!doctype html><style>body {margin: 0} body > svg {
        display: block; width: ${publicationWidth}px; height: auto;
    }</style>${svg}`);
    await page.evaluate(() => document.fonts.ready);
    await page.locator("body > svg").screenshot({ path: path.join(path.dirname(view.svg), `svg-${publicationWidth}.png`) });
    await page.close();
}

async function checkView(context, view, publicationWidth, screenshots) {
    const page = await context.newPage();
    page.setDefaultTimeout(10000);
    await page.goto(pathToFileURL(view.canvas).href);
    const canvas = page.locator("canvas");
    const selection = page.locator("#mark");
    const [left, top, width, height] = view.bounds;
    for (const viewportWidth of [840, 400]) {
        await page.setViewportSize({ width: viewportWidth, height: 1800 });
        const box = await canvasBox(page, canvas);
        if (viewportWidth > publicationWidth) {
            assert.equal(box.width, publicationWidth);
            if (screenshots) {
                await canvas.screenshot({ path: path.join(path.dirname(view.canvas), `canvas-${publicationWidth}.png`) });
                await svgScreenshot(context, view, publicationWidth);
            }
        } else {
            assert.ok(box.width <= viewportWidth, `Canvas overflows ${viewportWidth}px viewport`);
        }
        assert.ok(Math.abs(box.height - box.width * height / width) < 1, "Canvas aspect ratio differs from geometry");
        const paintedFraction = await canvas.evaluate(element => {
            const pixels = element.getContext("2d");
            const { data } = pixels.getImageData(0, 0, element.width, element.height);
            let painted = 0;
            for (let alpha = 3; alpha < data.length; alpha += 4) {
                if (data[alpha] > 127) painted++;
            }
            return painted / (data.length / 4);
        });
        assert.ok(paintedFraction > 0.05, `Expected substantial Canvas artwork, got ${paintedFraction}`);
        for (const { id, point: [x, y] } of view.probes) {
            // Map the measured world point to the visible CSS box independently of the renderer.
            await page.mouse.click(box.x + (x - left) * box.width / width, box.y + (y - top) * box.height / height);
            assert.equal(await selection.inputValue(), id, `${view.canvas} at ${box.width}px`);
            assert.equal(await page.locator("#selection").textContent(), `Selected mark: ${id}`);
        }
    }
    await page.close();
}

async function main() {
    const { width, views, screenshots } = JSON.parse(fs.readFileSync(0, "utf8"));
    const browser = await chromium.launch({ executablePath: process.env.CHROME });
    try {
        for (const deviceScaleFactor of [1, 2]) {
            const context = await browser.newContext({ deviceScaleFactor, viewport: { width: 840, height: 1800 } });
            for (const view of views) await checkView(context, view, width, screenshots && deviceScaleFactor === 1);
            await context.close();
        }
    } finally {
        await browser.close();
    }
}

main().catch(error => {
    console.error(error);
    process.exitCode = 1;
});
