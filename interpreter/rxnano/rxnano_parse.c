/*
 * cREXX License (MIT)
 *
 * Stateless, arena-backed PARSEPLAN (0x50 v1/v2/v3) engine for rxnano.
 * Zero static global plan-cache RAM; small templates use stack arrays and
 * spill cleanly to nano_alloc() only for wide plans or long Unicode strings.
 */

#include <ctype.h>
#include "rxnano_internal.h"

#define NP_OK       0
#define NP_FIELD    1
#define NP_INPUT    2
#define NP_INVALID -1
#define NP_UNICODE -2
#define NP_RANGE   -3
#define NP_NOMEM   -4
#define NP_CONV    -5

enum np_stage { NS_SCAN = 0, NS_PRE, NS_BEGIN, NS_CTRL, NS_TRAIL, NS_DONE };

typedef struct np_span {
    size_t start, bytes, chars;
} np_span;

typedef struct np_item {
    uint8_t  kind, flags;
    uint16_t operand;
    uint32_t slot;
    size_t   literal, bytes, chars;
    uint64_t movement;
} np_item;

typedef struct np_res {
    uint8_t     kind;
    const char *lit;
    size_t      bytes, chars;
    uint64_t    movement;
} np_res;

typedef struct np_state {
    rxnano_vm           *vm;
    const char          *src;
    size_t               src_bytes, src_chars;
    const unsigned char *plan;
    size_t               plan_len;
    size_t              *offsets;
    np_item             *items;
    np_span             *caps;
    uint8_t              own_offsets, own_items, own_caps;
    size_t               count, results, dynamics;
    int                  classic_num, sec_mode;
    enum np_stage        stage;
    size_t               idx, pre, cur, cap_start, pend_item, rel_anchor, match_start;
    int                  pending, pre_started, pre_rel;
    uint8_t              shared_kind;
    np_res               shared;
    char                *shared_owned;
    size_t               in_idx;
    int                  in_ready;
    np_res               in_val;
    char                *in_owned;
    size_t               ev_item;
    size_t               ev_slot;
    np_span              field;
} np_state;

static uint8_t np_eff_kind(const np_item *it) {
    if (it->kind == 7u) return 2u;
    return it->kind >= 8u ? (uint8_t)(it->kind - 5u) : it->kind;
}

static void np_free_in(np_state *p) {
    if (p->in_owned) { nano_free(p->vm, p->in_owned); p->in_owned = NULL; }
    p->in_ready = 0;
}

static void np_cleanup(np_state *p) {
    np_free_in(p);
    if (p->shared_owned) { nano_free(p->vm, p->shared_owned); p->shared_owned = NULL; }
    if (p->own_offsets && p->offsets) nano_free(p->vm, p->offsets);
    if (p->own_items && p->items) nano_free(p->vm, p->items);
    if (p->own_caps && p->caps) nano_free(p->vm, p->caps);
}

static size_t np_byte_off(const np_state *p, size_t ch) {
    if (ch >= p->src_chars) return p->src_bytes;
    return p->offsets ? p->offsets[ch] : ch;
}

static np_span np_mk_span(const np_state *p, size_t first, size_t chars) {
    np_span r;
    size_t st = first ? first - 1u : 0u;
    if (st > p->src_chars) st = p->src_chars;
    if (chars > p->src_chars - st) chars = p->src_chars - st;
    r.start = np_byte_off(p, st);
    r.bytes = np_byte_off(p, st + chars) - r.start;
    r.chars = chars;
    return r;
}

static int np_blank(const np_state *p, size_t pos1) {
    return pos1 <= p->src_chars && p->src[np_byte_off(p, pos1 - 1u)] == ' ';
}

static size_t np_find_lit(const np_state *p, size_t start1, const np_res *lit) {
    size_t off, lo, hi;
    const char *cand, *last;
    if (!lit->bytes || !start1 || start1 > p->src_chars) return 0u;
    off = np_byte_off(p, start1 - 1u);
    if (lit->bytes > p->src_bytes - off) return 0u;
    cand = p->src + off;
    last = p->src + p->src_bytes - lit->bytes;
    while (cand <= last) {
        cand = (const char *)memchr(cand, (unsigned char)lit->lit[0], (size_t)(last - cand) + 1u);
        if (!cand) return 0u;
        if (memcmp(cand, lit->lit, lit->bytes) == 0) {
            off = (size_t)(cand - p->src);
            if (!p->offsets) return off + 1u;
            lo = 0u; hi = p->src_chars;
            while (lo < hi) {
                size_t mid = lo + (hi - lo) / 2u;
                if (p->offsets[mid] < off) lo = mid + 1u;
                else hi = mid;
            }
            return lo + 1u;
        }
        cand++;
    }
    return 0u;
}

static int np_eq_at(const np_state *p, size_t start1, const np_res *lit) {
    size_t off;
    if (!start1 || start1 - 1u > p->src_chars || lit->chars > p->src_chars - (start1 - 1u)) return 0;
    off = np_byte_off(p, start1 - 1u);
    return lit->bytes <= p->src_bytes - off &&
           (!lit->bytes || memcmp(p->src + off, lit->lit, lit->bytes) == 0);
}

static size_t np_move_cur(const np_state *p, size_t cur, const np_res *it) {
    size_t room;
    if (it->kind == 3u) {
        if (!it->movement) return 1u;
        return it->movement > (uint64_t)(p->src_chars + 1u) ? p->src_chars + 1u : (size_t)it->movement;
    }
    if (it->kind == 4u) {
        room = p->src_chars + 1u - cur;
        return it->movement > (uint64_t)room ? p->src_chars + 1u : cur + (size_t)it->movement;
    }
    return it->movement >= (uint64_t)cur ? 1u : cur - (size_t)it->movement;
}

static int np_parse_pos(const char *txt, size_t len, uint64_t *out_mv) {
    size_t i = 0u;
    uint64_t acc = 0u;
    int digits = 0;
    if (memchr(txt, 0, len)) return NP_CONV;
    while (i < len && isspace((unsigned char)txt[i])) i++;
    if (i < len && txt[i] == '+') i++;
    while (i < len && txt[i] >= '0' && txt[i] <= '9') {
        uint64_t d = (uint64_t)(txt[i] - '0');
        if (acc > (UINT64_C(9223372036854775807) - d) / 10u) return NP_CONV;
        acc = acc * 10u + d;
        digits = 1;
        i++;
    }
    while (i < len && isspace((unsigned char)txt[i])) i++;
    if (!digits || i != len) return NP_CONV;
    *out_mv = acc;
    return NP_OK;
}

static int np_decode_plan(np_state *p, np_item *stk_items, size_t stk_icap,
                          np_span *stk_caps, size_t stk_ccap) {
    size_t off, hdr, i, stored = 0u, completed = 0u, pend_slot = 0u;
    int pend = 0;
    uint8_t ver;
    if (p->plan_len < 8u || p->plan[0] != 0x50u) return NP_INVALID;
    ver = p->plan[1];
    hdr = (size_t)nano_read_le16(p->plan + 2u);
    if (ver == 1u) {
        if (hdr != 8u) return NP_INVALID;
    } else if (ver == 2u || ver == 3u) {
        if (hdr != 12u || p->plan_len < 12u || (p->plan[10] & ~1u) || p->plan[11]) return NP_INVALID;
        p->dynamics = (size_t)nano_read_le16(p->plan + 8u);
        p->classic_num = (p->plan[10] & 1u) != 0u;
        p->sec_mode = (ver == 3u);
    } else return NP_INVALID;

    p->count = (size_t)nano_read_le16(p->plan + 4u);
    p->results = (size_t)nano_read_le16(p->plan + 6u);
    if (!p->count) return NP_INVALID;

    if (p->count <= stk_icap) {
        memset(stk_items, 0, p->count * sizeof(np_item));
        p->items = stk_items;
    } else {
        p->items = (np_item *)nano_zalloc(p->vm, p->count * sizeof(np_item));
        if (!p->items) return NP_NOMEM;
        p->own_items = 1u;
    }
    if (p->results && !p->sec_mode) {
        if (p->results <= stk_ccap) {
            memset(stk_caps, 0, p->results * sizeof(np_span));
            p->caps = stk_caps;
        } else {
            p->caps = (np_span *)nano_zalloc(p->vm, p->results * sizeof(np_span));
            if (!p->caps) return NP_NOMEM;
            p->own_caps = 1u;
        }
    }

    off = hdr;
    for (i = 0u; i < p->count; i++) {
        np_item *it = &p->items[i];
        if (p->plan_len - off < 2u) return NP_INVALID;
        it->kind = p->plan[off++];
        it->flags = p->plan[off++];
        switch (it->kind) {
            case 1u:
                if (it->flags & ~1u) return NP_INVALID;
                if (p->sec_mode && pend) return NP_INVALID;
                if (pend && pend_slot) completed = pend_slot;
                pend = 1; pend_slot = 0u;
                if (it->flags) it->slot = (uint32_t)(pend_slot = ++stored);
                break;
            case 2u: {
                size_t chs = 0u;
                if (it->flags || p->plan_len - off < 8u) return NP_INVALID;
                it->bytes = (size_t)nano_read_le32(p->plan + off);
                it->chars = (size_t)nano_read_le32(p->plan + off + 4u);
                off += 8u;
                if (it->bytes > p->plan_len - off) return NP_INVALID;
                it->literal = off;
                if (!nano_utf8_validate((const char *)p->plan + off, it->bytes, &chs)) return NP_UNICODE;
                if (chs != it->chars) return NP_INVALID;
                off += it->bytes;
                break;
            }
            case 3u: case 4u: case 5u:
                if ((it->flags & ~1u) || p->plan_len - off < 8u) return NP_INVALID;
                if (p->sec_mode && it->flags) return NP_INVALID;
                it->movement = nano_read_le64(p->plan + off);
                if (it->movement > UINT64_C(9223372036854775807)) return NP_INVALID;
                off += 8u;
                break;
            case 6u:
                if (it->flags || p->sec_mode) return NP_INVALID;
                break;
            case 7u: case 8u: case 9u: case 10u:
                if (ver == 1u || (it->flags & ~1u) || p->plan_len - off < 2u) return NP_INVALID;
                if (p->sec_mode && it->flags) return NP_INVALID;
                it->operand = nano_read_le16(p->plan + off);
                off += 2u;
                if (it->flags) { if (it->operand >= completed) return NP_INVALID; }
                else if (it->operand >= p->dynamics) return NP_INVALID;
                break;
            default:
                return NP_INVALID;
        }
        if (it->kind != 1u && pend) {
            if (pend_slot) completed = pend_slot;
            pend = 0;
        }
    }
    return (off == p->plan_len && stored == p->results) ? NP_OK : NP_INVALID;
}

static int np_resolve(np_state *p, size_t index, np_res *out) {
    const np_item *it = &p->items[index];
    memset(out, 0, sizeof(*out));
    p->ev_item = index + 1u;
    p->ev_slot = (it->kind >= 7u && !it->flags) ? ((size_t)it->operand + 1u) : 0u;
    out->kind = np_eff_kind(it);
    out->movement = it->movement;
    if (it->kind == 2u) {
        out->lit = (const char *)p->plan + it->literal;
        out->bytes = it->bytes;
        out->chars = it->chars;
    }
    if (it->kind < 7u) return NP_OK;
    if (it->flags) {
        np_span cap = p->caps[it->operand];
        if (it->kind == 7u) {
            out->lit = p->src + cap.start;
            out->bytes = cap.bytes;
            out->chars = cap.chars;
            return NP_OK;
        }
        return np_parse_pos(p->src + cap.start, cap.bytes, &out->movement);
    }
    if (p->in_ready && p->in_idx == index) {
        *out = p->in_val;
        return NP_OK;
    }
    np_free_in(p);
    p->in_idx = index;
    p->ev_slot = (size_t)it->operand + 1u;
    return NP_INPUT;
}

static int np_supply(np_state *p, const char *txt, size_t len) {
    const np_item *it = &p->items[p->in_idx];
    size_t chs = 0u;
    if (!txt) txt = "";
    if (!nano_utf8_validate(txt, len, &chs)) return NP_UNICODE;
    memset(&p->in_val, 0, sizeof(p->in_val));
    p->in_val.kind = np_eff_kind(it);
    if (it->kind == 7u) {
        p->in_owned = nano_strdup_len(p->vm, txt, len);
        if (!p->in_owned) return NP_NOMEM;
        p->in_val.lit = p->in_owned;
        p->in_val.bytes = len;
        p->in_val.chars = chs;
    } else {
        int rc = np_parse_pos(txt, len, &p->in_val.movement);
        if (rc != NP_OK) return rc;
    }
    p->in_ready = 1;
    return NP_OK;
}

static size_t np_store_implicit(np_state *p, np_span *fld) {
    size_t first = p->cap_start, after;
    while (first <= p->src_chars && np_blank(p, first)) first++;
    if (first > p->src_chars) {
        *fld = np_mk_span(p, first, 0u);
        return p->src_chars + 1u;
    }
    after = first;
    while (after <= p->src_chars && !np_blank(p, after)) after++;
    *fld = np_mk_span(p, first, after - first);
    if (after <= p->src_chars) after++;
    return after;
}

static np_span np_store_word(const np_state *p, int raw) {
    size_t first = p->cap_start, ws = first, after;
    if (first > p->src_chars) return np_mk_span(p, first, 0u);
    while (ws <= p->src_chars && np_blank(p, ws)) ws++;
    if (ws > p->src_chars) return np_mk_span(p, first, p->src_chars - first + 1u);
    after = ws;
    while (after <= p->src_chars && !np_blank(p, after)) after++;
    if (!raw) return np_mk_span(p, ws, after - ws);
    while (after <= p->src_chars && np_blank(p, after)) after++;
    return np_mk_span(p, first, after - first);
}

static int np_emit_field(np_state *p, np_span fld) {
    size_t slot = p->items[p->pend_item].slot;
    if (slot && p->caps) p->caps[slot - 1u] = fld;
    p->field = fld;
    p->ev_item = p->pend_item + 1u;
    p->ev_slot = slot;
    p->pending = 0;
    p->cap_start = 0u;
    return NP_FIELD;
}

static int np_step(np_state *p) {
    np_res it;
    np_span fld;
    int st;

    if (p->sec_mode) {
        size_t end = p->src_chars + 1u;
        for (;;) {
            size_t first, pos;
            if (p->idx == p->count) {
                if (p->pending) {
                    fld = np_mk_span(p, p->cur, end - p->cur);
                    return np_emit_field(p, fld);
                }
                return NP_OK;
            }
            if (p->items[p->idx].kind == 1u) {
                p->pend_item = p->idx++;
                p->pending = 1;
                continue;
            }
            st = np_resolve(p, p->idx, &it);
            if (st != NP_OK) return st;
            first = (it.kind == 4u || it.kind == 5u) ? p->match_start : p->cur;
            if (it.kind == 2u) {
                pos = it.bytes ? np_find_lit(p, p->cur, &it) : 0u;
                if (p->pending) fld = np_mk_span(p, first, (pos ? pos : end) - first);
                if (pos) { p->match_start = pos; p->cur = pos + it.chars; }
                else { p->match_start = p->cur = end; }
            } else {
                pos = np_move_cur(p, p->match_start, &it);
                if (p->pending) fld = np_mk_span(p, first, pos > first ? pos - first : end - first);
                p->match_start = p->cur = pos;
            }
            np_free_in(p);
            p->idx++;
            if (p->pending) return np_emit_field(p, fld);
        }
    }

    for (;;) {
        switch (p->stage) {
            case NS_SCAN:
                if (p->idx == p->count) {
                    if (p->pending) {
                        fld = np_mk_span(p, p->cap_start,
                                         p->cap_start > p->src_chars ? 0u : p->src_chars - p->cap_start + 1u);
                        p->stage = NS_DONE;
                        return np_emit_field(p, fld);
                    }
                    p->stage = NS_TRAIL;
                } else if (p->items[p->idx].kind == 1u) {
                    p->stage = NS_PRE;
                    if (p->pending) {
                        p->cur = np_store_implicit(p, &fld);
                        return np_emit_field(p, fld);
                    }
                } else if (p->pending) p->stage = NS_CTRL;
                else p->idx++;
                break;

            case NS_PRE:
                if (!p->pre_started) {
                    if (p->shared_kind == 3u) p->cur = np_move_cur(p, p->cur, &p->shared);
                    else if (p->shared_kind == 8u) {
                        if (p->shared.chars >= p->cur) p->cur = p->src_chars + 1u;
                        else {
                            size_t pos = p->cur - p->shared.chars;
                            p->cur = np_eq_at(p, pos, &p->shared) ? pos : p->src_chars + 1u;
                        }
                    }
                    p->shared_kind = 0u;
                    if (p->shared_owned) { nano_free(p->vm, p->shared_owned); p->shared_owned = NULL; }
                    p->pre_rel = 0;
                    p->pre_started = 1;
                }
                while (p->pre < p->idx) {
                    const np_item *raw = &p->items[p->pre];
                    uint8_t fol, nxt;
                    if (raw->kind >= 3u && raw->kind <= 5u && raw->flags) { p->pre++; continue; }
                    st = np_resolve(p, p->pre, &it);
                    if (st != NP_OK) return st;
                    fol = p->pre + 1u < p->idx ? np_eff_kind(&p->items[p->pre + 1u]) : 0u;
                    nxt = p->idx + 1u < p->count ? np_eff_kind(&p->items[p->idx + 1u]) : 0u;
                    if (it.kind == 2u) {
                        size_t pos;
                        int anc;
                        if (fol == 4u || fol == 5u) p->pre_rel = 1;
                        pos = it.bytes ? np_find_lit(p, p->cur, &it) : p->cur;
                        if (it.bytes && !pos) p->cur = p->src_chars + 1u;
                        else {
                            anc = (fol == 4u || fol == 5u) || ((!it.bytes || it.lit[0] != ' ') && nxt == 4u);
                            p->rel_anchor = anc ? pos : 0u;
                            p->cur = anc ? pos : pos + it.chars;
                        }
                    } else if (it.kind == 6u) {
                        while (p->cur <= p->src_chars && np_blank(p, p->cur)) p->cur++;
                    } else p->cur = np_move_cur(p, p->cur, &it);
                    np_free_in(p);
                    p->pre++;
                }
                if (p->pre_rel) p->rel_anchor = 0u;
                p->pre_started = 0;
                p->stage = NS_BEGIN;
                break;

            case NS_BEGIN:
                p->pend_item = p->idx;
                p->cap_start = p->cur;
                p->pending = 1;
                p->pre = ++p->idx;
                p->stage = NS_SCAN;
                break;

            case NS_CTRL:
                st = np_resolve(p, p->idx, &it);
                if (st != NP_OK) return st;
                if (it.kind == 2u) {
                    size_t pos = it.bytes ? np_find_lit(p, p->cur, &it) : p->cur;
                    if (!it.bytes) {
                        fld = np_mk_span(p, p->cap_start, 0u);
                    } else if (!pos) {
                        fld = np_mk_span(p, p->cap_start,
                                         p->cap_start > p->src_chars ? 0u : p->src_chars - p->cap_start + 1u);
                        pos = p->src_chars + 1u;
                    } else {
                        p->rel_anchor = pos;
                        fld = np_mk_span(p, p->cap_start, pos - p->cap_start);
                        pos += it.chars;
                    }
                    p->cur = pos;
                    if (p->idx + 2u < p->count && p->items[p->idx + 1u].kind == 1u &&
                        np_eff_kind(&p->items[p->idx + 2u]) == 4u) {
                        p->shared = it; p->shared_kind = 8u;
                        p->shared_owned = p->in_owned; p->in_owned = NULL;
                    }
                } else if (it.kind >= 3u && it.kind <= 5u) {
                    size_t c = p->cur, pos;
                    int anc = (it.kind == 4u || it.kind == 5u) && p->rel_anchor != 0u;
                    if (anc) { c = p->rel_anchor; p->rel_anchor = 0u; }
                    pos = np_move_cur(p, c, &it);
                    if (pos <= p->cap_start) {
                        fld = np_store_word(p, it.kind == 5u);
                        if (it.kind != 5u || anc) pos = p->cap_start;
                    } else fld = np_mk_span(p, p->cap_start, pos - p->cap_start);
                    p->cur = pos;
                    p->rel_anchor = 0u;
                    if (it.kind == 3u && p->idx + 1u < p->count && p->items[p->idx + 1u].kind == 1u) {
                        p->shared = it; p->shared_kind = 3u;
                    }
                } else {
                    p->cur = np_store_implicit(p, &fld);
                }
                np_free_in(p);
                p->pre = ++p->idx;
                p->stage = NS_SCAN;
                return np_emit_field(p, fld);

            case NS_TRAIL:
                while (p->pre < p->count) {
                    st = np_resolve(p, p->pre, &it);
                    if (st != NP_OK) return st;
                    np_free_in(p);
                    p->pre++;
                }
                p->stage = NS_DONE;
                break;

            case NS_DONE:
                return NP_OK;
        }
    }
}

int nano_parseplan_exec(rxnano_vm *vm, nano_value *res_vec, const nano_value *src_str,
                        const char *plan_bytes, size_t plan_len,
                        int *out_sig, const char **out_msg) {
    np_state st;
    np_item stk_items[16];
    np_span stk_caps[16];
    size_t stk_offs[64];
    char stk_src_copy[128];
    char *heap_src_copy = NULL;
    const char *src_ptr;
    size_t src_len;
    int src_ascii;
    int rc;
    nano_obj *ro;

    *out_sig = RXSIGNAL_NONE;
    *out_msg = "";

    nano_get_str_view(src_str, &src_ptr, &src_len, &src_ascii);
    memset(&st, 0, sizeof(st));
    st.vm = vm;
    st.src = src_ptr;
    st.src_bytes = src_len;
    st.plan = (const unsigned char *)plan_bytes;
    st.plan_len = plan_len;

    if (src_ascii) {
        st.src_chars = src_len;
    } else if (!nano_utf8_validate(src_ptr, src_len, &st.src_chars)) {
        rc = NP_UNICODE;
        goto fail;
    }

    rc = np_decode_plan(&st, stk_items, 16u, stk_caps, 16u);
    if (rc != NP_OK) goto fail;

    ro = nano_get_obj(res_vec);
    if (st.dynamics && (!ro || (size_t)ro->num_attrs < st.results + st.dynamics)) {
        rc = NP_INVALID;
        goto fail;
    }

    /* Protect source string if src_str aliases one of res_vec's output attributes */
    if (src_len > 0u && ro) {
        size_t lim = st.results < (size_t)ro->num_attrs ? st.results : (size_t)ro->num_attrs;
        size_t s;
        for (s = 0u; s < lim; s++) {
            if (ro->attrs[s] == src_str) {
                char *cb = src_len <= sizeof(stk_src_copy)
                           ? stk_src_copy : (heap_src_copy = (char *)nano_alloc(vm, src_len));
                if (!cb) { rc = NP_NOMEM; goto fail; }
                memcpy(cb, src_ptr, src_len);
                st.src = cb;
                break;
            }
        }
    }

    if (st.src_chars != st.src_bytes) {
        size_t i, b = 0u;
        if (st.src_chars + 1u <= 64u) {
            st.offsets = stk_offs;
        } else {
            st.offsets = (size_t *)nano_alloc(vm, (st.src_chars + 1u) * sizeof(size_t));
            if (!st.offsets) { rc = NP_NOMEM; goto fail; }
            st.own_offsets = 1u;
        }
        for (i = 0u; i < st.src_chars; i++) {
            unsigned char ch = (unsigned char)st.src[b];
            st.offsets[i] = b;
            if (ch < 0x80u) b += 1u;
            else if ((ch & 0xE0u) == 0xC0u) b += 2u;
            else if ((ch & 0xF0u) == 0xE0u) b += 3u;
            else b += 4u;
        }
        st.offsets[st.src_chars] = st.src_bytes;
    }

    st.cur = 1u;
    st.match_start = 1u;
    if (!st.dynamics) {
        if (nano_obj_set_num_attrs(vm, res_vec, st.results) != RXNANO_OK) {
            rc = NP_NOMEM; goto fail;
        }
        ro = nano_get_obj(res_vec);
    }

    for (;;) {
        rc = np_step(&st);
        if (rc == NP_FIELD) {
            if (st.ev_slot > 0u && ro) {
                if (nano_set_str(vm, ro->attrs[st.ev_slot - 1u],
                                 st.src + st.field.start, st.field.bytes) != RXNANO_OK) {
                    rc = NP_NOMEM; break;
                }
            }
        } else if (rc == NP_INPUT) {
            const char *op_p;
            size_t op_l;
            nano_get_str_view(ro->attrs[st.results + st.ev_slot - 1u], &op_p, &op_l, NULL);
            rc = np_supply(&st, op_p, op_l);
            if (rc != NP_OK) break;
        } else break;
    }

    if (rc == NP_OK && (!ro || (size_t)ro->num_attrs != st.results)) {
        if (nano_obj_set_num_attrs(vm, res_vec, st.results) != RXNANO_OK) rc = NP_NOMEM;
    }

fail:
    {
        int classic_num = st.classic_num;
        np_cleanup(&st);
        if (heap_src_copy) nano_free(vm, heap_src_copy);
        if (rc == NP_OK) return RXNANO_OK;
        switch (rc) {
            case NP_UNICODE: *out_sig = RXSIGNAL_UNICODE_ERROR; *out_msg = "Invalid Unicode text in PARSEPLAN"; break;
            case NP_RANGE:   *out_sig = RXSIGNAL_OUT_OF_RANGE;  *out_msg = "PARSEPLAN extent out of range"; break;
            case NP_NOMEM:   *out_sig = RXSIGNAL_FAILURE;       *out_msg = "Out of arena memory in PARSEPLAN"; break;
            case NP_CONV:
                *out_sig = classic_num ? RXSIGNAL_CLASSIC_SYNTAX : RXSIGNAL_CONVERSION_ERROR;
                *out_msg = "Dynamic PARSE position is not a nonnegative integer";
                break;
            default:
                *out_sig = RXSIGNAL_INVALID_ARGUMENTS;
                *out_msg = "Invalid compiled PARSEPLAN descriptor";
                break;
        }
        return RXNANO_ERR_ARGS;
    }
}

/* =========================================================================
 * Mandatory Core Native Object Provider: rxparse.cursor (Arena-Backed)
 * ========================================================================= */
enum np_cur_phase {
    NPC_READY = 0, NPC_FIELD, NPC_INPUT, NPC_DONE, NPC_CLOSED, NPC_FAILED
};

typedef struct nano_parse_cursor {
    rxnano_vm         *vm;
    size_t             refs;
    enum np_cur_phase  phase;
    char              *src_owned;
    unsigned char     *plan_owned;
    np_state           st;
} nano_parse_cursor;

static void npc_copy_payload(void *dst_val, void *src_val);
static void npc_fin_payload(void *val);

static const rxpa_native_payload_ops g_npc_ops = {
    "rxparse.cursor", npc_copy_payload, npc_fin_payload
};

static nano_parse_cursor *npc_unwrap(const nano_value *v) {
    const nano_bin *b = NULL;
    nano_parse_cursor *c = NULL;
    if (!v) return NULL;
    if (v->kind == NANO_KIND_BIN) b = v->u.bin;
    else if (v->kind == NANO_KIND_COMPOSITE && (v->u.comp->facets & NANO_FACET_BIN)) b = v->u.comp->bin;
    if (!b || b->ops != &g_npc_ops || b->byte_len != sizeof(c)) return NULL;
    memcpy(&c, b->data, sizeof(c));
    return c;
}

static void npc_close_buffers(nano_parse_cursor *c) {
    if (!c) return;
    np_cleanup(&c->st);
    memset(&c->st.field, 0, sizeof(c->st.field));
    c->st.own_offsets = c->st.own_items = c->st.own_caps = 0u;
    c->st.offsets = NULL; c->st.items = NULL; c->st.caps = NULL;
    if (c->src_owned)  { nano_free(c->vm, c->src_owned);  c->src_owned = NULL; }
    if (c->plan_owned) { nano_free(c->vm, c->plan_owned); c->plan_owned = NULL; }
}

static void npc_release(nano_parse_cursor *c) {
    if (c && --c->refs == 0u) {
        rxnano_vm *vm = c->vm;
        npc_close_buffers(c);
        nano_free(vm, c);
    }
}

static void npc_copy_payload(void *dst_val, void *src_val) {
    nano_parse_cursor *c = npc_unwrap((const nano_value *)src_val);
    nano_value *dv = (nano_value *)dst_val;
    if (!c || !dv) return;
    c->refs++;
    if (nano_set_bin(c->vm, dv, &c, sizeof(c)) != RXNANO_OK) {
        npc_release(c);
        return;
    }
    dv->u.bin->ops = &g_npc_ops;
}

static void npc_fin_payload(void *val) {
    npc_release(npc_unwrap((const nano_value *)val));
}

static void npc_set_signal(rxnano_vm *vm, nano_value *sig, int code, int classic_num) {
    int sc;
    const char *msg;
    switch (code) {
        case NP_UNICODE: sc = RXSIGNAL_UNICODE_ERROR; msg = "Invalid Unicode text in compiled PARSE"; break;
        case NP_RANGE:   sc = RXSIGNAL_OUT_OF_RANGE;  msg = "Compiled PARSE storage extent is not representable"; break;
        case NP_NOMEM:   sc = RXSIGNAL_FAILURE;       msg = "Cannot allocate compiled PARSE state"; break;
        case NP_CONV:
            sc  = classic_num ? RXSIGNAL_CLASSIC_SYNTAX : RXSIGNAL_CONVERSION_ERROR;
            msg = classic_num
                ? "RXC-LC-26.4: Positional parameter of parsing template must be a whole number"
                : "Dynamic PARSE position is not a nonnegative native integer";
            break;
        default:
            sc = RXSIGNAL_INVALID_ARGUMENTS; msg = "Invalid compact compiled PARSE descriptor"; break;
    }
    nano_set_int(vm, sig, sc);
    (void)nano_set_str_comp(vm, sig, msg, strlen(msg));
}

static void npc_factory(rxinteger argc, rxpa_attribute_value *argv,
                        rxpa_attribute_value ret, rxpa_attribute_value sig) {
    rxnano_vm *vm = nano_rxpa_active_vm();
    const char *sp; size_t sl; int s_asc;
    const unsigned char *pp; size_t pl;
    nano_parse_cursor *c;
    nano_value *rv = (nano_value *)ret, *sv = (nano_value *)sig;
    int rc;

    if (!vm || argc != 2 || !argv || !argv[0] || !argv[1]) {
        if (vm && sv) npc_set_signal(vm, sv, NP_INVALID, 0);
        return;
    }
    nano_get_str_view((const nano_value *)argv[0], &sp, &sl, &s_asc);
    nano_get_bin_view((const nano_value *)argv[1], &pp, &pl);

    c = (nano_parse_cursor *)nano_zalloc(vm, sizeof(*c));
    if (!c) { npc_set_signal(vm, sv, NP_NOMEM, 0); return; }
    c->vm = vm;
    c->refs = 1u;
    c->phase = NPC_READY;
    c->src_owned = nano_strdup_len(vm, sp, sl);
    c->plan_owned = pl ? (unsigned char *)nano_alloc(vm, pl) : NULL;
    if (!c->src_owned || (pl && !c->plan_owned)) {
        npc_release(c);
        npc_set_signal(vm, sv, NP_NOMEM, 0);
        return;
    }
    if (pl) memcpy(c->plan_owned, pp, pl);

    c->st.vm = vm;
    c->st.src = c->src_owned;
    c->st.src_bytes = sl;
    c->st.plan = c->plan_owned;
    c->st.plan_len = pl;
    if (s_asc) c->st.src_chars = sl;
    else if (!nano_utf8_validate(c->src_owned, sl, &c->st.src_chars)) {
        npc_release(c);
        npc_set_signal(vm, sv, NP_UNICODE, 0);
        return;
    }

    rc = np_decode_plan(&c->st, NULL, 0u, NULL, 0u);
    if (rc != NP_OK) {
        int cn = c->st.classic_num;
        npc_release(c);
        npc_set_signal(vm, sv, rc, cn);
        return;
    }
    if (c->st.src_chars != c->st.src_bytes) {
        size_t i, b = 0u;
        c->st.offsets = (size_t *)nano_alloc(vm, (c->st.src_chars + 1u) * sizeof(size_t));
        if (!c->st.offsets) { npc_release(c); npc_set_signal(vm, sv, NP_NOMEM, 0); return; }
        c->st.own_offsets = 1u;
        for (i = 0u; i < c->st.src_chars; i++) {
            unsigned char ch = (unsigned char)c->st.src[b];
            c->st.offsets[i] = b;
            b += (ch < 0x80u) ? 1u : (((ch & 0xE0u) == 0xC0u) ? 2u : (((ch & 0xF0u) == 0xE0u) ? 3u : 4u));
        }
        c->st.offsets[c->st.src_chars] = c->st.src_bytes;
    }
    c->st.cur = 1u;
    c->st.match_start = 1u;

    if (nano_set_bin(vm, rv, &c, sizeof(c)) != RXNANO_OK) {
        npc_release(c);
        npc_set_signal(vm, sv, NP_NOMEM, 0);
        return;
    }
    rv->u.bin->ops = &g_npc_ops;
    if (nano_rxpa_set_object_type_cur(rv, "rxparse.cursor") != 0) {
        nano_val_clear(vm, rv);
        npc_set_signal(vm, sv, NP_NOMEM, 0);
        return;
    }
    nano_set_int(vm, sv, RXSIGNAL_NONE);
}

static void npc_next(rxinteger argc, rxpa_attribute_value *argv,
                     rxpa_attribute_value ret, rxpa_attribute_value sig) {
    rxnano_vm *vm = nano_rxpa_active_vm();
    nano_parse_cursor *c = (argc >= 1 && argv) ? npc_unwrap((const nano_value *)argv[0]) : NULL;
    int rc;
    if (!vm || !c || c->vm != vm) { if (vm && sig) npc_set_signal(vm, (nano_value *)sig, NP_INVALID, 0); return; }
    if (argc != 1) { c->phase = NPC_FAILED; npc_set_signal(vm, (nano_value *)sig, NP_INVALID, c->st.classic_num); return; }
    if (c->phase == NPC_DONE) { nano_set_int(vm, (nano_value *)ret, 0); nano_set_int(vm, (nano_value *)sig, RXSIGNAL_NONE); return; }
    if (c->phase != NPC_READY && c->phase != NPC_FIELD) {
        c->phase = NPC_FAILED;
        npc_set_signal(vm, (nano_value *)sig, NP_INVALID, c->st.classic_num);
        return;
    }
    c->phase = NPC_READY;
    c->st.ev_item = c->st.ev_slot = 0u;
    rc = np_step(&c->st);
    if (rc < 0) {
        c->phase = NPC_FAILED;
        npc_set_signal(vm, (nano_value *)sig, rc, c->st.classic_num);
        return;
    }
    c->phase = (rc == NP_FIELD) ? NPC_FIELD : ((rc == NP_INPUT) ? NPC_INPUT : NPC_DONE);
    if (rc == NP_OK) c->st.ev_item = c->st.ev_slot = 0u;
    nano_set_int(vm, (nano_value *)ret, rc);
    nano_set_int(vm, (nano_value *)sig, RXSIGNAL_NONE);
}

static void npc_item(rxinteger argc, rxpa_attribute_value *argv,
                     rxpa_attribute_value ret, rxpa_attribute_value sig) {
    rxnano_vm *vm = nano_rxpa_active_vm();
    nano_parse_cursor *c = (argc >= 1 && argv) ? npc_unwrap((const nano_value *)argv[0]) : NULL;
    if (!vm || !c || c->vm != vm || argc != 1) {
        if (c) c->phase = NPC_FAILED;
        if (vm && sig) npc_set_signal(vm, (nano_value *)sig, NP_INVALID, c ? c->st.classic_num : 0);
        return;
    }
    nano_set_int(vm, (nano_value *)ret,
                 (c->phase == NPC_FIELD || c->phase == NPC_INPUT || c->phase == NPC_FAILED)
                 ? (int64_t)c->st.ev_item : 0);
    nano_set_int(vm, (nano_value *)sig, RXSIGNAL_NONE);
}

static void npc_slot(rxinteger argc, rxpa_attribute_value *argv,
                     rxpa_attribute_value ret, rxpa_attribute_value sig) {
    rxnano_vm *vm = nano_rxpa_active_vm();
    nano_parse_cursor *c = (argc >= 1 && argv) ? npc_unwrap((const nano_value *)argv[0]) : NULL;
    if (!vm || !c || c->vm != vm || argc != 1) {
        if (c) c->phase = NPC_FAILED;
        if (vm && sig) npc_set_signal(vm, (nano_value *)sig, NP_INVALID, c ? c->st.classic_num : 0);
        return;
    }
    nano_set_int(vm, (nano_value *)ret,
                 (c->phase == NPC_FIELD || c->phase == NPC_INPUT || c->phase == NPC_FAILED)
                 ? (int64_t)c->st.ev_slot : 0);
    nano_set_int(vm, (nano_value *)sig, RXSIGNAL_NONE);
}

static void npc_text(rxinteger argc, rxpa_attribute_value *argv,
                     rxpa_attribute_value ret, rxpa_attribute_value sig) {
    rxnano_vm *vm = nano_rxpa_active_vm();
    nano_parse_cursor *c = (argc >= 1 && argv) ? npc_unwrap((const nano_value *)argv[0]) : NULL;
    if (!vm || !c || c->vm != vm || argc != 1 || c->phase != NPC_FIELD) {
        if (c) c->phase = NPC_FAILED;
        if (vm && sig) npc_set_signal(vm, (nano_value *)sig, NP_INVALID, c ? c->st.classic_num : 0);
        return;
    }
    if (nano_set_str(vm, (nano_value *)ret, c->st.src + c->st.field.start, c->st.field.bytes) != RXNANO_OK) {
        c->phase = NPC_FAILED;
        npc_set_signal(vm, (nano_value *)sig, NP_NOMEM, c->st.classic_num);
        return;
    }
    nano_set_int(vm, (nano_value *)sig, RXSIGNAL_NONE);
}

static void npc_supply(rxinteger argc, rxpa_attribute_value *argv,
                       rxpa_attribute_value ret, rxpa_attribute_value sig) {
    rxnano_vm *vm = nano_rxpa_active_vm();
    nano_parse_cursor *c = (argc >= 1 && argv) ? npc_unwrap((const nano_value *)argv[0]) : NULL;
    const char *tp; size_t tl;
    int rc;
    (void)ret;
    if (!vm || !c || c->vm != vm || argc != 2 || !argv[1] || c->phase != NPC_INPUT) {
        if (c) c->phase = NPC_FAILED;
        if (vm && sig) npc_set_signal(vm, (nano_value *)sig, NP_INVALID, c ? c->st.classic_num : 0);
        return;
    }
    nano_get_str_view((const nano_value *)argv[1], &tp, &tl, NULL);
    rc = np_supply(&c->st, tp, tl);
    if (rc != NP_OK) {
        c->phase = NPC_FAILED;
        npc_set_signal(vm, (nano_value *)sig, rc, c->st.classic_num);
        return;
    }
    c->phase = NPC_READY;
    nano_set_int(vm, (nano_value *)sig, RXSIGNAL_NONE);
}

static void npc_close(rxinteger argc, rxpa_attribute_value *argv,
                      rxpa_attribute_value ret, rxpa_attribute_value sig) {
    rxnano_vm *vm = nano_rxpa_active_vm();
    nano_parse_cursor *c = (argc >= 1 && argv) ? npc_unwrap((const nano_value *)argv[0]) : NULL;
    (void)ret;
    if (!vm || !c || c->vm != vm || argc != 1) {
        if (c) c->phase = NPC_FAILED;
        if (vm && sig) npc_set_signal(vm, (nano_value *)sig, NP_INVALID, c ? c->st.classic_num : 0);
        return;
    }
    npc_close_buffers(c);
    c->phase = NPC_CLOSED;
    c->st.ev_item = c->st.ev_slot = 0u;
    nano_set_int(vm, (nano_value *)sig, RXSIGNAL_NONE);
}

int nano_rxpa_register_parse_cursor(rxnano_vm *vm) {
    if (rxnano_register_native(vm, "rxparse.cursor.\xc2\xa7" "factory", npc_factory) != RXNANO_OK ||
        rxnano_register_native(vm, "rxparse.cursor.next",   npc_next)   != RXNANO_OK ||
        rxnano_register_native(vm, "rxparse.cursor.item",   npc_item)   != RXNANO_OK ||
        rxnano_register_native(vm, "rxparse.cursor.slot",   npc_slot)   != RXNANO_OK ||
        rxnano_register_native(vm, "rxparse.cursor.text",   npc_text)   != RXNANO_OK ||
        rxnano_register_native(vm, "rxparse.cursor.supply", npc_supply) != RXNANO_OK ||
        rxnano_register_native(vm, "rxparse.cursor.close",  npc_close)  != RXNANO_OK) {
        return RXNANO_ERR_NOMEM;
    }
    return RXNANO_OK;
}
