/* The native SVG is measured in a clean Chromium document at its fitted size. */
(async () => {
    const output = document.getElementById("reading-output");
    const ns = "http://www.w3.org/2000/svg";
    const sampling = 3;
    const leaves = "rect,path,circle,text,line";
    const input = JSON.parse(document.getElementById("input").textContent);
    const [left, top, width, height] = input.bounds;
    const scale = Math.min(input.viewport.width_px / width, input.viewport.height_px / height);
    const root = document.importNode(
        new DOMParser().parseFromString(input.svg, "image/svg+xml").documentElement, true,
    );
    const target = (svg, id) => svg.querySelector(`[data-reading-target="${CSS.escape(id)}"]`);
    const marker = (svg, item) => {
        const id = item.getAttribute("marker-end")?.match(/^url\(#([\w-]+)\)$/)?.[1];
        return id ? svg.querySelector(`marker[id="${CSS.escape(id)}"] > path`) : null;
    };

    root.style.cssText = `position:absolute;left:0;top:0;width:${width * scale}px;height:${height * scale}px`;
    document.body.append(root);

    const canvas = document.createElement("canvas");
    const context = canvas.getContext("2d", {willReadFrequently: true});

    const strokeRadius = item => Number(item.getAttribute("stroke-width")) * scale / 2;

    function cropFor(...items) {
        const bounds = items.map(item => item.getBoundingClientRect());
        const padding = Math.max(2, 18 * scale, ...items.map(strokeRadius));
        const x = Math.floor((Math.min(...bounds.map(b => b.left)) - padding) * sampling);
        const y = Math.floor((Math.min(...bounds.map(b => b.top)) - padding) * sampling);
        const w = Math.ceil((Math.max(...bounds.map(b => b.right)) + padding) * sampling) - x;
        const h = Math.ceil((Math.max(...bounds.map(b => b.bottom)) + padding) * sampling) - y;
        if (![x, y, w, h].every(Number.isSafeInteger) || w <= 0 || h <= 0 || w * h > 9_000_000) {
            return null;
        }
        return {x, y, w, h};
    }

    async function pixels(crop, setup) {
        // Match the scene's world-to-display transform even when the crop
        // extends beyond the fitted viewport. This keeps both clip variants
        // on the same subpixel grid.
        const {x, y, w, h} = crop;
        const svg = document.createElementNS(ns, "svg");
        svg.setAttribute("width", w);
        svg.setAttribute("height", h);
        svg.setAttribute("viewBox", [
            left + x / (sampling * scale), top + y / (sampling * scale),
            w / (sampling * scale), h / (sampling * scale),
        ].join(" "));
        const scene = root.cloneNode(true);
        scene.removeAttribute("style");
        scene.setAttribute("x", left);
        scene.setAttribute("y", top);
        scene.setAttribute("width", width);
        scene.setAttribute("height", height);
        scene.setAttribute("overflow", "hidden");
        svg.append(scene);
        setup(scene);
        const image = new Image();
        image.src = "data:image/svg+xml;charset=utf-8," + encodeURIComponent(
            new XMLSerializer().serializeToString(svg),
        );
        await image.decode();
        canvas.width = w;
        canvas.height = h;
        context.drawImage(image, 0, 0);
        return context.getImageData(0, 0, w, h).data;
    }

    function isolated(scene, ids, kind, unclipped) {
        const items = new Set(ids.map(id => target(scene, id)));
        for (const leaf of scene.querySelectorAll(leaves)) {
            if (!items.has(leaf) && !leaf.closest("defs,clipPath,marker")) leaf.setAttribute("display", "none");
        }
        for (const item of items) {
            if (kind === "glyph") {
                item.setAttribute("stroke", "none");
                item.setAttribute("text-decoration", "none");
            } else if (kind === "arrow") {
                item.setAttribute("stroke", "none");
            } else {
                item.removeAttribute("marker-end");
            }
            if (unclipped) {
                for (let element = item; element; element = element.parentElement) {
                    element.removeAttribute("clip-path");
                    if (element.localName === "svg") element.setAttribute("overflow", "visible");
                    if (element === scene) break;
                }
            }
        }
    }

    function hideInk(scene, id, kind) {
        const item = target(scene, id);
        if (kind === "glyph") item.setAttribute("fill", "none");
        else item.setAttribute("display", "none");
    }

    function coveringInk(scene, id) {
        const item = target(scene, id);
        for (const leaf of scene.querySelectorAll(leaves)) {
            if (!leaf.closest("defs,clipPath,marker") &&
                    !(item.compareDocumentPosition(leaf) & Node.DOCUMENT_POSITION_FOLLOWING)) {
                leaf.setAttribute("display", "none");
            }
        }
    }

    function rgbAt(data, i) {
        // Composite against the profile's white page, like displaying the SVG.
        const alpha = data[i + 3] / 255;
        return [0, 1, 2].map(offset => data[i + offset] * alpha + 255 * (1 - alpha));
    }

    function luminance(rgb) {
        return rgb.map(channel => {
            const c = channel / 255;
            return c <= 0.04045 ? c / 12.92 : ((c + 0.055) / 1.055) ** 2.4;
        }).reduce((value, channel, index) => value + channel * [0.2126, 0.7152, 0.0722][index], 0);
    }

    function rasterPoint(crop, i) {
        const j = i / 4;
        return [(crop.x + j % crop.w + 0.5) / sampling,
            (crop.y + Math.floor(j / crop.w) + 0.5) / sampling];
    }

    function glyphBounds(crop, mask) {
        let x = Infinity, y = Infinity, right = -Infinity, bottom = -Infinity;
        for (let pixel = 0; pixel < mask.length / 4; pixel++) {
            if (mask[4 * pixel + 3] < 128) continue;
            const col = pixel % crop.w;
            const row = Math.floor(pixel / crop.w);
            x = Math.min(x, col);
            y = Math.min(y, row);
            right = Math.max(right, col + 1);
            bottom = Math.max(bottom, row + 1);
        }
        return Number.isFinite(x)
            ? [(crop.x + x) / sampling, (crop.y + y) / sampling, (right - x) / sampling, (bottom - y) / sampling]
            : null;
    }

    function activationReads(item, crop, mask) {
        const near = [], obscuring = [];
        let closest = null;
        for (const bar of root.querySelectorAll("rect[data-box-id]")) {
            const style = getComputedStyle(bar);
            const box = bar.getBoundingClientRect();
            const fill = style.fill !== "none" && Number(style.fillOpacity) > 0;
            const stroke = style.stroke === "none" || Number(style.strokeOpacity) === 0
                ? 0 : (Number.parseFloat(style.strokeWidth) || 0) * scale / 2;
            if ((!stroke && !fill) || style.visibility !== "visible" ||
                    !Number(style.opacity) || !box.width || !box.height) continue;
            const id = bar.getAttribute("data-box-id");
            let overlap = false;
            for (let i = 0; i < mask.length; i += 4) {
                if (mask[i + 3] < 128) continue;
                const [x, y] = rasterPoint(crop, i);
                const gap = Math.hypot(Math.max(box.left - stroke - x, x - box.right - stroke, 0),
                    Math.max(box.top - stroke - y, y - box.bottom - stroke, 0));
                if (closest === null || gap < closest.gap_px) closest = {id, gap_px: gap, point_px: [x, y]};
                if (gap > 0) continue;
                const insideStroke = x > box.left + stroke && x < box.right - stroke
                    && y > box.top + stroke && y < box.bottom - stroke;
                if (!fill && insideStroke) continue;
                overlap = true;
                break;
            }
            if (!overlap) continue;
            near.push(id);
            const paintsAfter = item.compareDocumentPosition(bar) & Node.DOCUMENT_POSITION_FOLLOWING;
            if (paintsAfter) obscuring.push(id);
        }
        return {closest_activation: closest, activations_overlapping_glyphs: near, obscuring_activations: obscuring};
    }

    function inkMetrics(kind, crop, raw, clipped, cover, backing) {
        const rawBounds = glyphBounds(crop, raw);
        const inkBounds = glyphBounds(crop, clipped);
        let visible = 0, retained = 0, cut = false, samples = 0, belowLimit = 0, weakest = null;
        const limit = kind === "glyph" ? input.min_contrast.glyph : input.min_contrast.graphic;
        for (let i = 0; i < clipped.length; i += 4) {
            if (raw[i + 3] >= 128 && clipped[i + 3] < 128) cut = true;
            if (clipped[i + 3] < 128) continue;
            retained++;
            if (cover[i + 3] < 128) visible++;
            if (clipped[i + 3] < 250 || cover[i + 3] > 5) continue;
            const foreground = rgbAt(clipped, i);
            const background = rgbAt(backing, i);
            const values = [luminance(foreground), luminance(background)].sort((a, b) => a - b);
            const ratio = (values[1] + 0.05) / (values[0] + 0.05);
            if (weakest === null || ratio < weakest.ratio) {
                weakest = {ratio, point_px: rasterPoint(crop, i), foreground, background};
            }
            samples++;
            if (ratio < limit) belowLimit++;
        }
        for (let i = 3; i < clipped.length; i += 4) {
            if (cover[i] >= 128) clipped[i] = 0;
        }
        const visibleBounds = glyphBounds(crop, clipped);
        const extent = visibleBounds
            ? (kind === "glyph" ? visibleBounds[3] : Math.min(...visibleBounds.slice(2))) : 0;
        return {
            raw_bounds_px: rawBounds, clipped_bounds_px: inkBounds, extent_px: extent,
            visible_bounds_px: visibleBounds, clipped: cut, visible: visible > 0,
            painted_fraction: retained ? visible / retained : 0,
            contrast: weakest?.ratio ?? null, weakest, contrast_samples: samples, below_contrast_limit: belowLimit,
        };
    }

    async function readInk(id, kind, crop, cover, backing) {
        const raw = await pixels(crop, scene => isolated(scene, [id], kind, true));
        const clipped = await pixels(crop, scene => isolated(scene, [id], kind, false));
        const activations = id.startsWith("message:") ? activationReads(target(root, id), crop, clipped) : {};
        return {...inkMetrics(kind, crop, raw, clipped, cover, backing), ...activations};
    }

    async function readGroup(group) {
        const keys = group.members.map(id => "route:" + id);
        if (!keys.length) return {reason: "No symbol strokes to measure"};
        const crop = cropFor(...keys.map(id => target(root, id)));
        if (!crop) return {reason: "Group raster exceeds the supported crop size"};
        const raw = await pixels(crop, scene => isolated(scene, keys, "stroke", true));
        const clipped = await pixels(crop, scene => isolated(scene, keys, "stroke", false));
        const backing = await pixels(crop, scene => {
            for (const id of [...keys, ...group.attachments.map(id => "route:" + id)])
                hideInk(scene, id, "stroke");
        });
        // Black and white probes preserve DOM paint order, opacity and clipping.
        // Their difference is the visible group's coverage, even when a different
        // mark paints between two components. Peers never obscure their own union.
        const probe = color => pixels(crop, scene => {
            for (const id of keys) target(scene, id).setAttribute("stroke", color);
        });
        const black = await probe("#000000");
        const white = await probe("#ffffff");
        const cover = new Uint8ClampedArray(clipped.length);
        for (let i = 0; i < clipped.length; i += 4) {
            const alpha = clipped[i + 3];
            if (!alpha) continue;
            const delta = (white[i] - black[i]) * white[i + 3] / 255;
            cover[i + 3] = 255 * (1 - delta / alpha);
        }
        const invisible = [];
        for (let k = 0; k < keys.length; k++) {
            const member = await pixels(crop, scene => isolated(scene, [keys[k]], "stroke", false));
            const peers = keys.filter(key => key !== keys[k]);
            const otherInk = await pixels(crop, scene => isolated(scene, peers, "stroke", false));
            let visible = false, hasDistinctInk = false, visibleDistinctInk = false;
            for (let i = 3; i < member.length; i += 4) {
                if (member[i] < 128) continue;
                visible ||= cover[i] < 128;
                if (otherInk[i] < 128) {
                    hasDistinctInk = true;
                    visibleDistinctInk ||= cover[i] < 128;
                }
            }
            // A visible shared stem cannot rescue a completely covered drop.
            if (!(hasDistinctInk ? visibleDistinctInk : visible)) {
                invisible.push(group.members[k]);
            }
        }
        return {...inkMetrics("stroke", crop, raw, clipped, cover, backing), invisible_members: invisible};
    }

    async function captionContacts(id, crop, routeIds) {
        // Measure conflicts with the glyph ink at this display size. The white
        // text halo can otherwise make a shaft disappear under its own caption.
        const glyph = await pixels(crop, scene => isolated(scene, [id], "glyph", false));
        const box = target(root, id).getBoundingClientRect();
        const findings = [];
        for (const other of routeIds) {
            const key = "route:" + other;
            const path = target(root, key);
            const routeBox = path.getBoundingClientRect();
            const margin = Math.max(2, strokeRadius(path));
            if (routeBox.right + margin < box.left || routeBox.left - margin > box.right ||
                routeBox.bottom + margin < box.top || routeBox.top - margin > box.bottom) continue;
            const stroke = await pixels(crop, scene => isolated(scene, [key], "stroke", false));
            let hits = 0, witness;
            for (let i = 0; i < glyph.length; i += 4) {
                if (glyph[i + 3] < 128 || stroke[i + 3] < 128) continue;
                hits++;
                if (!witness) witness = rasterPoint(crop, i);
            }
            if (hits) findings.push({route: other, overlap_px2: hits / (sampling * sampling), point_px: witness});
        }
        return findings;
    }

    try {
        await document.fonts.ready;
        const labels = Object.create(null);
        const routes = Object.create(null);
        const groups = Object.create(null);
        for (const {id, text} of input.labels) {
            const crop = cropFor(target(root, id));
            if (crop === null) {
                labels[id] = {text, reason: "Glyph raster exceeds the supported crop size"};
                continue;
            }
            const backing = await pixels(crop, scene => hideInk(scene, id, "glyph"));
            const cover = await pixels(crop, scene => coveringInk(scene, id));
            labels[id] = {text, ...await readInk(id, "glyph", crop, cover, backing)};
            if (input.caption_routes && id.startsWith("span:")) {
                labels[id].route_contacts = await captionContacts(id, crop, input.caption_routes);
            }
        }
        for (const group of input.groups) groups[group.id] = await readGroup(group);
        for (const {id, head, attachments} of input.routes) {
            const key = "route:" + id;
            const item = target(root, key);
            const crop = cropFor(item);
            const reason = {reason: "Route raster exceeds the supported crop size"};
            if (crop === null) {
                routes[id] = head === "none" ? {stroke: reason} : {stroke: reason, arrow: reason};
                continue;
            }
            const backing = await pixels(crop, scene => {
                hideInk(scene, key, "stroke");
                for (const peer of attachments) hideInk(scene, "route:" + peer, "stroke");
            });
            const cover = await pixels(crop, scene => coveringInk(scene, key));
            const stroke = await readInk(key, "stroke", crop, cover, backing);
            routes[id] = {stroke};
            if (head !== "none") {
                const arrow = marker(root, item) ? await readInk(key, "arrow", crop, cover, backing)
                    : {clipped: false, extent_px: 0, visible: false, painted_fraction: 0, contrast: null};
                routes[id].arrow = {head, ...arrow};
            }
        }
        output.textContent = JSON.stringify({
            scale, width_px: width * scale, height_px: height * scale, sampling_per_px: sampling,
            browser: navigator.userAgent, labels, routes, groups,
        });
    } catch (error) {
        output.textContent = JSON.stringify({error: String(error)});
    } finally {
        root.remove();
    }
})();
