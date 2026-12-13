#!/bin/sh
# Check requested roles against native geometry, SVG paint and exported pixels.
set -eu
bundle=$(cd "${1:?pass the staged alpha bundle directory}" && pwd -P)
tool="$bundle/bin/crexx-diagram"
export PATH=/usr/bin:/bin
unset CREXX_PROVIDER_PATH DIAGRAM_RXVM DIAGRAM_REPLAY_IMAGE DIAGRAM_UML_IMAGE_DIR
work=$(mktemp -d "${TMPDIR:-/tmp}/diagram-alpha-edges.XXXXXXXX")
trap 'find "$work" -depth -delete' EXIT
cd "$work"
cp "$bundle/Clinic/transport.model" "$bundle/Clinic/repeat-riders.model" .
cp "$bundle/Clinic/exception.diagram" control.diagram
sed -E 's/^(show reuse-details)( .*)$/\1 style=warning\2/' control.diagram > warning.diagram
sed -E -e 's/^show confirmed$/show confirmed style=accent/' \
    -e 's/^(show incomplete)( .*)$/\1 style=muted\2/' warning.diagram > roles.diagram
sed 's/style=warning/style=bright/' warning.diagram > invalid.diagram
if "$tool" draw invalid.diagram invalid > diagnostic 2>&1; then
    echo 'Unexpected acceptance of unsupported edge style' >&2
    exit 1
fi
grep -Eq 'invalid\.diagram:.*style' diagnostic
test ! -e invalid

svg_value() {
    xmllint --xpath "string($1)" "$2/diagram.svg"
}

assert_svg() {
    directory=$1 id=$2 role=$3 paint=$4
    path="//*[local-name()='path' and @data-id='$id']"
    test "$(svg_value "$path/@stroke" "$directory")" = "$paint"
    test "$(svg_value "$path/@fill" "$directory")" = none
    marker=arrow
    if [ "$role" != default ]; then marker="arrow-$role"; fi
    test "$(svg_value "$path/@marker-end" "$directory")" = "url(#$marker)"
    definition="//*[local-name()='marker' and @id='$marker']"
    test "$(svg_value "$definition/@orient" "$directory")" = auto
    test "$(svg_value "$definition/@refX" "$directory")" = 8
    test "$(svg_value "$definition/*[local-name()='path']/@fill" "$directory")" = "$paint"
}

cat > check.js <<'EOF'
ObjC.import('AppKit')

function require(ok, message) {
    if (!ok) throw Error(message)
}

function read(path) {
    return JSON.parse(ObjC.unwrap($.NSString.stringWithContentsOfFileEncodingError(path, $.NSUTF8StringEncoding, null)))
}

function edge(edges, id) {
    return edges.find(item => item.id === id)
}

function luminance(colour) {
    return colour.slice(1).match(/../g).map(hex => parseInt(hex, 16) / 255)
        .map(value => value <= 0.04045 ? value / 12.92 : ((value + 0.055) / 1.055) ** 2.4)
        .reduce((total, value, i) => total + value * [0.2126, 0.7152, 0.0722][i], 0)
}

function checkPaint(geometry, png, colour) {
    const bitmap = $.NSBitmapImageRep.imageRepWithContentsOfFile(png)
    const pixelWidth = Number(bitmap.pixelsWide)
    require(pixelWidth === 640, 'publication PNG width')
    const [left, top, width] = geometry.bounds
    const scale = pixelWidth / width
    const rgb = colour.slice(1).match(/../g).map(hex => parseInt(hex, 16))
    const points = edge(geometry.edges, 'reuse-details').points
    const [x, y] = points[points.length - 1]
    const [previousX, previousY] = points[points.length - 2]
    // Sample pixel centres in world points. The wing box is outside the 1.5 pt shaft.
    function hasPaint(worldX, worldY, dx, dy, minBack, maxBack, minAcross, maxAcross) {
        const cx = (worldX - left) * scale, cy = (worldY - top) * scale
        for (let iy = Math.floor(cy - 9 * scale); iy <= cy + 9 * scale; iy++) {
            for (let ix = Math.floor(cx - 9 * scale); ix <= cx + 9 * scale; ix++) {
                const px = (ix + 0.5 - cx) / scale, py = (iy + 0.5 - cy) / scale
                const back = -dx * px - dy * py, across = Math.abs(-dy * px + dx * py)
                if (back < minBack || back > maxBack || across < minAcross || across > maxAcross) continue
                const pixel = bitmap.colorAtXY(ix, iy)
                const actual = [pixel.redComponent, pixel.greenComponent, pixel.blueComponent]
                if (pixel.alphaComponent > 0.99 && actual.every((value, i) => Math.abs(value * 255 - rgb[i]) <= 18))
                    return true
            }
        }
        return false
    }
    const [start, end] = points.slice(1).map((point, i) => [points[i], point])
        .reduce((longest, segment) => length(segment) > length(longest) ? segment : longest)
    function length([a, b]) { return Math.hypot(b[0] - a[0], b[1] - a[1]) }
    require(hasPaint((start[0] + end[0]) / 2, (start[1] + end[1]) / 2,
        Math.sign(end[0] - start[0]), Math.sign(end[1] - start[1]), -3, 3, 0, 0.7),
        png + ': arrow shaft uses ' + colour)
    require(hasPaint(x, y, Math.sign(x - previousX), Math.sign(y - previousY), 5, 7.8, 1.1, 2.4),
        png + ': arrowhead wing uses ' + colour)
}

function run([theme, ordinary, accent, muted, warning]) {
    const palette = {default: ordinary, accent, muted, warning}
    const base = read(theme + '-control/diagram.json')
    const styled = read(theme + '-warning/diagram.json')
    const projected = read(theme + '-warning/diagram.projection.json')
    const shortcut = edge(projected.relationships, 'reuse-details')
    require(shortcut.fields.style === 'warning' && shortcut.from === 'receive' && shortcut.to === 'assign',
            'projected shortcut request and direction')
    require(Object.keys(palette).every(role => styled.edge_palette[role] === palette[role]), theme + ': resolved palette')
    const canvas = luminance(styled.theme ? styled.theme.canvas : '#FFFFFF')
    for (const paint of Object.values(palette)) {
        const connector = luminance(paint)
        require((Math.max(canvas, connector) + 0.05) / (Math.min(canvas, connector) + 0.05) >= 3,
                theme + ': connector contrast on canvas')
    }
    require(JSON.stringify(base.nodes) === JSON.stringify(styled.nodes) &&
            JSON.stringify(base.bounds) === JSON.stringify(styled.bounds), theme + ': unchanged nodes and bounds')
    require(base.edges.length === 5 && styled.edges.length === 5, 'same five Clinic edges')
    for (const prior of base.edges) {
        const drawn = edge(styled.edges, prior.id)
        const role = prior.id === 'reuse-details' ? 'warning' : 'default'
        require(prior.style === 'default' && prior.stroke === ordinary && drawn.style === role &&
                drawn.stroke === palette[role] && drawn.head === undefined, theme + ': paint and head of ' + prior.id)
        require(JSON.stringify({...drawn, style: prior.style, stroke: prior.stroke}) === JSON.stringify(prior),
                theme + ': retained endpoints, ports and path of ' + prior.id)
    }
    if (theme === 'daylight') {
        checkPaint(base, 'control.png', ordinary)
        checkPaint(styled, 'warning.png', warning)
    }
    if (theme === 'lagoon') {
        const roles = read('other-roles/diagram.json')
        require(edge(roles.edges, 'confirmed').style === 'accent' && edge(roles.edges, 'confirmed').stroke === accent,
                'accent geometry')
        require(edge(roles.edges, 'incomplete').style === 'muted' && edge(roles.edges, 'incomplete').stroke === muted,
                'muted geometry')
    }
}
EOF

while read -r theme ordinary accent muted warning; do
    "$tool" draw control.diagram "$theme-control" --theme "$theme" --connectors square
    "$tool" draw warning.diagram "$theme-warning" --theme "$theme" --connectors square
    for id in review confirmed incomplete update reuse-details; do
        assert_svg "$theme-control" "$id" default "$ordinary"
        if [ "$id" = reuse-details ]; then
            assert_svg "$theme-warning" "$id" warning "$warning"
        else
            assert_svg "$theme-warning" "$id" default "$ordinary"
        fi
    done
    case "$theme" in
        daylight)
            "$tool" inspect "$theme-warning" --edge reuse-details > shortcut.json
            test "$(plutil -extract style raw -o - shortcut.json)" = warning
            test "$(plutil -extract stroke raw -o - shortcut.json)" = "$warning"
            "$tool" export "$theme-control" control.png --width 640
            "$tool" export "$theme-warning" warning.png --width 640 ;;
        lagoon)
            "$tool" draw roles.diagram other-roles --theme lagoon
            assert_svg other-roles confirmed accent "$accent"
            assert_svg other-roles incomplete muted "$muted" ;;
    esac
    osascript -l JavaScript check.js "$theme" "$ordinary" "$accent" "$muted" "$warning"
done <<'COLOURS'
original #475569 #1d4ed8 #64748b #92400e
daylight #42566D #1D4ED8 #64748B #92400E
midnight #A3C9EB #77CCF5 #859FBC #F2BC68
lagoon #286661 #107464 #607B79 #95611D
COLOURS

sed 's/type next-step meta=relationship/type next-step meta=relationship directed=false/' transport.model > symmetric-transport.model
sed 's/"transport.model"/"symmetric-transport.model"/' repeat-riders.model > symmetric.model
sed 's/"repeat-riders.model"/"symmetric.model"/' warning.diagram > symmetric.diagram
"$tool" draw symmetric.diagram symmetric --theme original
path="//*[local-name()='path' and @data-id='reuse-details']"
test "$(svg_value "$path/@stroke" symmetric)" = '#92400e'
test -z "$(svg_value "$path/@marker-end" symmetric)"
echo RXDIAGRAM_ALPHA_EDGES_OK
