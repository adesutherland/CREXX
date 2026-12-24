"""Check glyph-box spacing independently of Chromium and diagram layout."""

import math
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "examples"))

from diagram_caption_association import caption_association_review, segment_gap


def run():
    assert segment_gap((2, 4, 1, 1), (0, 0), (6, 6)) == math.sqrt(0.5)
    assert segment_gap((12, 3, 3, 2), (0, 0), (10, 0)) == math.sqrt(13)
    assert segment_gap((2, 4, 1, 1), (0, 0), (4, 8)) == 0

    geometry = {
        "bounds": [-100, -200, 400, 300],
        "nodes": [
            {"id": "a", "x": -100, "y": -130, "width": 20, "height": 20, "shape": "uml-component"},
            {"id": "b", "x": 100, "y": -130, "width": 20, "height": 20, "shape": "uml-interface"},
            {"id": "other", "x": -8, "y": -158, "width": 6, "height": 8, "shape": "uml-interface"},
        ],
        "spans": [{"id": "read", "source": "a", "target": "b", "label": "read",
                   "points": [[-80, -120], [100, -120]]}],
    }
    clear_ink = {"visible": True, "painted_fraction": 1, "clipped": False, "route_contacts": []}

    def inspect(glyph_box, **changes):
        ink = {**clear_ink, "visible_bounds_px": glyph_box, **changes}
        return caption_association_review(geometry, {"span:read": ink}, 0.5)

    nearby = (30, 26, 25, 8)
    near, = inspect(nearby)
    assert near["reasons"] == ["near-unrelated-box"], near
    assert near["nearest_unrelated_node"] == {"id": "other", "bounds_css_px": (46, 21, 3, 4),
                                              "clearance_css_px": 1}, near
    assert near["own_segment_clearance_lower_bound_css_px"] == 6, near
    far, = inspect((30, 65, 25, 8))
    assert far["reasons"] == ["far-from-own-segment"], far
    assert far["own_segment_clearance_lower_bound_css_px"] == 25, far
    assert far["far_segment_threshold_css_px"] == 16, far

    assert not inspect((30, 30, 25, 8))
    assert not inspect(nearby, visible=False)
    assert not inspect(nearby, painted_fraction=0.99)
    assert not inspect(nearby, clipped=True)
    assert not inspect(nearby, route_contacts=[{"route": "read"}])
    geometry["spans"][0].update(target="a")
    assert not inspect(nearby)

    print("RXDIAGRAM_CAPTION_ASSOCIATION_OK")


if __name__ == "__main__":
    run()
