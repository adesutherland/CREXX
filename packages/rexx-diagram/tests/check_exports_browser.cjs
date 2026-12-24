// Exercise Canvas picking and compare the PDF heading with the SVG at publication size.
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

async function checkHeading(page, svgPng, pdfRaster, publicationWidth) {
    const [svg, pdf] = await page.evaluate(async ({ images, width }) => {
        const chart = document.querySelector('svg [data-id="outcomes"]');
        const outline = chart.querySelector('[data-part="outline"]').getBoundingClientRect();
        const heading = chart.querySelector('[data-text-id="title"]').getBoundingClientRect();
        const unit = chart.querySelector('[data-text-id="unit"]').getBoundingClientRect();
        const origin = chart.ownerSVGElement.getBoundingClientRect();
        const headingMid = (heading.top + heading.bottom) / 2;
        const unitMid = (unit.top + unit.bottom) / 2;
        // Give both rasters the same title row, inside the chart border and above the unit.
        const left = Math.ceil(outline.left - origin.left + 2);
        const right = Math.floor(outline.right - origin.left - 2);
        const top = Math.floor((outline.top + headingMid) / 2 - origin.top);
        const bottom = Math.ceil((headingMid + unitMid) / 2 - origin.top);
        const canvas = document.createElement("canvas");
        canvas.width = right - left;
        canvas.height = bottom - top;
        const context = canvas.getContext("2d");
        const samples = [];
        for (const png of images) {
            const image = new Image();
            image.src = `data:image/png;base64,${png}`;
            await image.decode();
            if (image.naturalWidth !== width || image.naturalHeight < bottom) {
                throw new Error(`Expected a ${width}px publication raster containing the heading`);
            }
            context.drawImage(image, left, top, canvas.width, canvas.height, 0, 0, canvas.width, canvas.height);
            const { data } = context.getImageData(0, 0, canvas.width, canvas.height);
            const background = data[1]; // The green channel of the clear top-left crop pixel.
            let inkLeft = canvas.width;
            let inkRight = -1;
            let darkness = 0;
            for (let pixel = 0; pixel < data.length / 4; pixel++) {
                const difference = background - data[4 * pixel + 1];
                if (difference > 30) {
                    const x = pixel % canvas.width;
                    inkLeft = Math.min(inkLeft, x);
                    inkRight = Math.max(inkRight, x);
                }
                darkness += Math.max(0, difference);
            }
            const inkWidth = inkRight - inkLeft + 1;
            if (inkWidth <= 0) throw new Error("No heading ink in the publication raster");
            samples.push({ width: inkWidth, weight: darkness / inkWidth });
        }
        return samples;
    }, { images: [svgPng.toString("base64"), fs.readFileSync(pdfRaster, "base64")], width: publicationWidth });
    const comparison = `PDF heading measured ${pdf.width}px at ${pdf.weight.toFixed(1)} darkness per column. `
        + `SVG heading measured ${svg.width}px at ${svg.weight.toFixed(1)} darkness per column.`;
    // A different font or weight should fail without requiring identical antialiasing.
    assert.ok(Math.abs(pdf.width / svg.width - 1) <= 0.05, `Heading width differs. ${comparison}`);
    assert.ok(Math.abs(pdf.weight / svg.weight - 1) <= 0.12, `Heading weight differs. ${comparison}`);
}

async function svgScreenshot(context, view, publicationWidth, screenshots, headingRaster) {
    const page = await context.newPage();
    page.setDefaultTimeout(0);
    const svg = fs.readFileSync(view.svg, "utf8");
    await page.setContent(`<!doctype html><style>body {margin: 0} body > svg {
        display: block; width: ${publicationWidth}px; height: auto;
    }</style>${svg}`);
    await page.evaluate(() => document.fonts.ready);
    const output = screenshots ? path.join(path.dirname(view.svg), `svg-${publicationWidth}.png`) : undefined;
    const png = await page.locator("body > svg").screenshot({ path: output });
    if (headingRaster) await checkHeading(page, png, headingRaster, publicationWidth);
    await page.close();
}

async function checkView(context, view, publicationWidth, screenshots, headingRaster) {
    const page = await context.newPage();
    page.setDefaultTimeout(0);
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
            }
            if (screenshots || headingRaster) {
                await svgScreenshot(context, view, publicationWidth, screenshots, headingRaster);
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
    const browser = await chromium.launch({timeout: 0,  executablePath: process.env.CHROME });
    try {
        for (const deviceScaleFactor of [1, 2]) {
            const context = await browser.newContext({ deviceScaleFactor, viewport: { width: 840, height: 1800 } });
            for (const view of views) {
                await checkView(context, view, width, screenshots && deviceScaleFactor === 1,
                    deviceScaleFactor === 1 && view.heading_pdf_raster);
            }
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
