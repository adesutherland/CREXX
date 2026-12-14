/* cREXX License (MIT). Direct RXPA classes; C++ owners remain VM-local. */
#include "crexxpa.h"
#include "diagram_engine.hpp"

#include <atomic>
#include <cstring>
#include <memory>
#include <new>
#include <optional>
#include <utility>

#ifndef DECL_ONLY
namespace {
struct Session {
    const rxpa_host_services_v1 *host;
    std::atomic_size_t refs{1};
    explicit Session(const rxpa_host_services_v1 *services) : host(services) {}
};
thread_local Session *current = nullptr;
void release_session(Session *session) noexcept {
    if (session && session->refs.fetch_sub(1) == 1) delete session;
}
void *legacy_session() noexcept { return nullptr; }
void *create_session(const rxpa_host_services_v1 *host) noexcept {
    if (!rxpa_host_has_object_set_type(host) || !rxpa_host_has_string_view(host) ||
        !rxpa_host_has_string_set(host)) return nullptr;
    return new (std::nothrow) Session(host);
}
void destroy_session(void *opaque) noexcept { release_session(static_cast<Session *>(opaque)); }
int enter_session(void *opaque, uint32_t, void **previous) noexcept {
    *previous = current; current = static_cast<Session *>(opaque); return 0;
}
void leave_session(void *previous) noexcept { current = static_cast<Session *>(previous); }
uint32_t capabilities(const char *name) noexcept {
    return name ? RXPA_PROCEDURE_CAP_SESSION_AFFINE : 0;
}

enum class Kind { document, result, diagnostic, settings, layout_input, positions, positioner };
struct Value {
    Session *session;
    std::atomic_size_t refs{1};
    Kind kind;
    std::shared_ptr<diagram::Document> document;
    std::shared_ptr<const diagram::Snapshot> result;
    diagram::Diagnostic diagnostic;
    diagram::Settings settings;
    std::shared_ptr<const diagram::LayoutInput> layout_input;
    std::shared_ptr<diagram::Positions> positions;
    std::string algorithm;
    int positioner_flags = 0;
    std::optional<diagram::Preference> preference;
    Value(Session *owner, std::shared_ptr<diagram::Document> data)
        : session(owner), kind(Kind::document), document(std::move(data)) { ++session->refs; }
    Value(Session *owner, std::shared_ptr<const diagram::Snapshot> data)
        : session(owner), kind(Kind::result), result(std::move(data)) { ++session->refs; }
    Value(Session *owner, diagram::Diagnostic data)
        : session(owner), kind(Kind::diagnostic), diagnostic(std::move(data)) { ++session->refs; }
    Value(Session *owner, diagram::Settings data)
        : session(owner), kind(Kind::settings), settings(data) { ++session->refs; }
    Value(Session *owner, std::shared_ptr<const diagram::LayoutInput> data)
        : session(owner), kind(Kind::layout_input), layout_input(std::move(data)) { ++session->refs; }
    Value(Session *owner, std::shared_ptr<diagram::Positions> data)
        : session(owner), kind(Kind::positions), positions(std::move(data)) { ++session->refs; }
    Value(Session *owner, std::string name, int flags)
        : session(owner), kind(Kind::positioner), algorithm(std::move(name)), positioner_flags(flags) { ++session->refs; }
    Value(Session *owner, diagram::Preference request)
        : session(owner), kind(Kind::positioner), algorithm(diagram::preferred_position_name),
          positioner_flags(diagram::preferred_position_capabilities), preference(std::move(request)) { ++session->refs; }
    ~Value() { document.reset(); result.reset(); layout_input.reset(); positions.reset(); release_session(session); }
};
void copy_value(void *, void *) noexcept;
void finalize_value(void *) noexcept;
const rxpa_native_payload_ops value_ops = {"diagram.owner.v1", copy_value, finalize_value};
Value *payload(rxpa_attribute_value value) noexcept {
    std::size_t size = 0;
    const rxpa_native_payload_ops *ops = nullptr;
    void *bytes = GETNATIVEPAYLOAD(value, &size, &ops, nullptr);
    Value *owner = nullptr;
    if (bytes && size == sizeof(owner) && ops == &value_ops) std::memcpy(&owner, bytes, size);
    return owner;
}
void release_value(Value *value) noexcept {
    if (value && value->refs.fetch_sub(1) == 1) delete value;
}
void copy_value(void *destination, void *source) noexcept {
    Value *owner = payload(source);
    if (owner) {
        ++owner->refs;
        if (SETNATIVEPAYLOAD(destination, &owner, sizeof(owner), &value_ops, 0)) release_value(owner);
    }
}
void finalize_value(void *value) noexcept { release_value(payload(value)); }
Value &resource(rxpa_attribute_value value, Kind kind) {
    Value *owner = payload(value);
    if (!current || !owner || owner->kind != kind || owner->session != current)
        throw std::runtime_error("invalid or foreign diagram owner");
    return *owner;
}
void clear_return(rxpa_attribute_value value) {
    if (SETNATIVEPAYLOAD(value, nullptr, 0, nullptr, 0))
        throw std::runtime_error("cannot clear diagram return value");
    SETNUMATTRS(value, 0);
}
void publish(rxpa_attribute_value value, std::unique_ptr<Value> owner, const char *type) {
    clear_return(value);
    Value *pointer = owner.get();
    if (SETNATIVEPAYLOAD(value, &pointer, sizeof(pointer), &value_ops, 0))
        throw std::runtime_error("cannot publish diagram payload");
    owner.release(); // The managed value now owns this reference, including on type failure.
    if (SETOBJECTTYPE(current->host, value, type)) {
        SETNATIVEPAYLOAD(value, nullptr, 0, nullptr, 0);
        throw std::runtime_error("cannot publish diagram class identity");
    }
}
void publish_result(rxpa_attribute_value value, std::shared_ptr<const diagram::Snapshot> result) {
    publish(value, std::make_unique<Value>(current, std::move(result)), "diagram.result");
}
void publish_diagnostic(rxpa_attribute_value value, diagram::Diagnostic diagnostic) {
    publish(value, std::make_unique<Value>(current, std::move(diagnostic)), "diagram.diagnostic");
}
void publish_positions(rxpa_attribute_value value, std::shared_ptr<diagram::Positions> positions) {
    publish(value, std::make_unique<Value>(current, std::move(positions)), "diagram.positions");
}
void integer(rxpa_attribute_value value, rxinteger result) {
    clear_return(value); SETINT(value, result);
}
void text(rxpa_attribute_value value, const std::string &result) {
    clear_return(value);
    if (SETSTRINGLENGTH(current->host, value, result.data(), result.size()))
        throw std::runtime_error("cannot publish complete diagram text");
}
std::string input(rxpa_attribute_value value, const char *operation, std::size_t limit) {
    const char *bytes = nullptr;
    std::size_t length = 0;
    if (current->host->string_view(value, &bytes, &length) || length > limit)
        throw diagram::Error({-1, operation, "", "text view unavailable or input byte limit exceeded"});
    return length ? std::string(bytes, length) : std::string();
}
template<class Fill> void array(rxpa_attribute_value result, std::size_t count, Fill fill) {
    clear_return(result);
    SETARRAYHI(result, static_cast<rxinteger>(count));
    for (std::size_t i = 0; i < count; ++i) fill(GETATTR(result, static_cast<rxinteger>(i)), i);
}
void array_text(rxpa_attribute_value result, const std::string &value) {
    if (SETSTRINGLENGTH(current->host, result, value.data(), value.size()))
        throw std::runtime_error("cannot publish complete diagram array text");
}

enum class Operation { create, fonts, sample_ink, label_width, label_height, set_label_lines, add_node, set_node_drawing, add_edge, add_reporting_edge, add_trunk, rebind_edge, set_edge_head,
                       set_edge_label, set_edge_style, set_edge_clearance, add_span,
                       add_loop_span, set_span_style, set_span_caption_offset, set_span_stroke_width,
                       add_anchored_box, layout, layout_view, last_result, doc_diagnostic, close,
                       status, svg, geometry, compare_graphs, result_diagnostic, code, operation, object_id, message,
                       create_settings, create_dot, create_neato, create_preferred, create_positions,
                       capture, reflow, reroute, refine, add_node_text, add_node_mark,
                       move, pin, unpin, add_above, remove_constraint, add_container, set_container_extent, set_parent,
                       set_connector_style, set_connector_spacing, set_theme, set_edge_palette, set_typeface,
                       add_port, pin_axis, unpin_axis, add_alignment, add_separation, add_edge_length, set_movement_weight, prefer_axis,
                       positioner_name, positioner_capabilities, position,
                       set_position, position_point, reject_positions, positions_status, positions_diagnostic,
                       node_ids, node_parents, container_ids, container_parents, container_padding,
                       widths, heights, edge_sources, edge_targets, edge_ids, edge_source_ids, edge_target_ids,
                       edge_source_ports, edge_target_ports, previous_x, previous_y,
                       pin_x, pin_y, pinned, pin_axes, document_id, revision, seed, use_previous, has_previous, has_cycles };
void apply_edit(diagram::Document &doc, const char *name, Operation operation, rxpa_attribute_value *args) {
    const auto id = [&](std::size_t index) { return input(args[index], name, 256); };
    switch (operation) {
    case Operation::add_node: doc.add_node(id(1), input(args[2], name, 4096), GETFLOAT(args[3]), GETFLOAT(args[4])); break;
    case Operation::set_label_lines: doc.set_label_lines(id(1), input(args[2], name, 4096)); break;
    case Operation::add_node_text:
        if (doc.closed) throw diagram::Error({-2, name, "", "document is closed"});
        doc.add_node_text(id(1), {id(2), input(args[3], name, 4096), input(args[6], name, 6),
                          input(args[7], name, 9), {GETFLOAT(args[4]), GETFLOAT(args[5])}});
        break;
    case Operation::add_node_mark: {
        if (doc.closed) throw diagram::Error({-2, name, "", "document is closed"});
        const auto share = GETFLOAT(args[7]);
        doc.add_node_mark(id(1), {id(2), id(3), input(args[4], name, 4096), input(args[5], name, 4096),
            input(args[11], name, 7), input(args[12], name, 7), GETFLOAT(args[6]),
            share == -1 ? std::nullopt : std::optional<double>(share),
            {GETFLOAT(args[8]), GETFLOAT(args[9])}, {}},
            input(args[10], name, diagram::node_drawing_path_limit));
        break;
    }
    case Operation::set_node_drawing:
        if (doc.closed) throw diagram::Error({-2, name, "", "document is closed"});
        doc.set_node_drawing(id(1), id(2), input(args[3], name, diagram::node_drawing_path_limit),
            input(args[4], name, diagram::node_drawing_path_limit), input(args[5], name, 7), input(args[6], name, 7));
        break;
    case Operation::add_edge: doc.add_edge(id(1), id(2), id(3), id(4), id(5)); break;
    case Operation::add_reporting_edge: doc.add_reporting_edge(id(1), id(2), id(3)); break;
    case Operation::add_trunk: {
        if (doc.closed) throw diagram::Error({-2, name, "", "document is closed"});
        const auto count = GETARRAYHI(args[2]);
        if (count < 2 || count > 256)
            throw diagram::Error({-1, name, id(1), "trunk requires between 2 and 256 edges"});
        std::vector<std::string> members;
        members.reserve(static_cast<std::size_t>(count));
        for (rxinteger i = 0; i < count; ++i) members.push_back(input(GETATTR(args[2], i), name, 256));
        doc.add_trunk(id(1), members);
        break;
    }
    case Operation::rebind_edge: doc.rebind_edge(id(1), id(2), id(3)); break;
    case Operation::set_edge_head:
        if (doc.closed) throw diagram::Error({-2, name, "", "document is closed"});
        doc.set_edge_head(id(1), id(2));
        break;
    case Operation::set_edge_style:
        if (doc.closed) throw diagram::Error({-2, name, "", "document is closed"});
        doc.set_edge_style(id(1), id(2));
        break;
    case Operation::set_edge_clearance:
        if (doc.closed) throw diagram::Error({-2, name, "", "document is closed"});
        doc.set_edge_clearance(id(1), GETFLOAT(args[2]));
        break;
    case Operation::add_span:
        if (doc.closed) throw diagram::Error({-2, name, "", "document is closed"});
        doc.add_span(id(1), id(2), {GETFLOAT(args[3]), GETFLOAT(args[4])},
            id(5), {GETFLOAT(args[6]), GETFLOAT(args[7])}, input(args[8], name, 4096), id(9), id(10));
        break;
    case Operation::add_loop_span:
        if (doc.closed) throw diagram::Error({-2, name, "", "document is closed"});
        doc.add_loop_span(id(1), id(2), {GETFLOAT(args[3]), GETFLOAT(args[4])},
            {GETFLOAT(args[5]), GETFLOAT(args[6])}, GETFLOAT(args[7]), input(args[8], name, 4096), id(9), id(10));
        break;
    case Operation::set_span_style:
        if (doc.closed) throw diagram::Error({-2, name, "", "document is closed"});
        doc.set_span_style(id(1), id(2), id(3));
        break;
    case Operation::set_span_caption_offset:
        if (doc.closed) throw diagram::Error({-2, name, "", "document is closed"});
        doc.set_span_caption_offset(id(1), {GETFLOAT(args[2]), GETFLOAT(args[3])});
        break;
    case Operation::set_span_stroke_width:
        if (doc.closed) throw diagram::Error({-2, name, "", "document is closed"});
        doc.set_span_stroke_width(id(1), GETFLOAT(args[2]));
        break;
    case Operation::add_anchored_box:
        if (doc.closed) throw diagram::Error({-2, name, "", "document is closed"});
        doc.add_anchored_box(id(1), id(2), {GETFLOAT(args[3]), GETFLOAT(args[4])},
            GETFLOAT(args[5]), GETFLOAT(args[6]), input(args[7], name, 7), input(args[8], name, 7));
        break;
    case Operation::add_container: doc.add_container(id(1), input(args[2], name, 4096), GETFLOAT(args[3])); break;
    case Operation::set_container_extent:
        doc.set_container_extent(id(1), {GETFLOAT(args[2]), GETFLOAT(args[3])}, GETFLOAT(args[4]), GETFLOAT(args[5]));
        break;
    case Operation::set_parent: doc.set_parent(id(1), id(2)); break;
    case Operation::add_port: doc.add_port(id(1), id(2), id(3), GETFLOAT(args[4])); break;
    case Operation::move: doc.move(id(1), {GETFLOAT(args[2]), GETFLOAT(args[3])}); break;
    case Operation::pin: doc.pin(id(1), {GETFLOAT(args[2]), GETFLOAT(args[3])}); break;
    case Operation::unpin: doc.unpin(id(1)); break;
    case Operation::pin_axis: doc.pin_axis(id(1), id(2), GETFLOAT(args[3])); break;
    case Operation::unpin_axis: doc.unpin_axis(id(1), id(2)); break;
    case Operation::add_above: doc.add_above(id(1), id(2), id(3), GETFLOAT(args[4])); break;
    case Operation::add_alignment: doc.add_alignment(id(1), id(2), id(3), id(4)); break;
    case Operation::add_separation: doc.add_separation(id(1), id(2), id(3), id(4), GETFLOAT(args[5])); break;
    case Operation::add_edge_length: doc.add_edge_length(id(1), id(2), GETFLOAT(args[3]), GETFLOAT(args[4])); break;
    case Operation::set_movement_weight: doc.set_movement_weight(id(1), GETFLOAT(args[2])); break;
    case Operation::prefer_axis: doc.prefer_axis(id(1), id(2), GETFLOAT(args[3]), GETFLOAT(args[4])); break;
    case Operation::set_edge_label: doc.set_edge_label(id(1), input(args[2], name, 4096)); break;
    case Operation::remove_constraint: doc.remove_constraint(id(1)); break;
    default: throw std::logic_error("invalid document edit");
    }
}
void dispatch(Operation operation, rxpa_attribute_value *args,
              rxpa_attribute_value result, rxpa_attribute_value signal, const char *method = nullptr) noexcept {
    try {
        if (!current) throw std::runtime_error("diagram VM session is unavailable");
        switch (operation) {
        case Operation::create:
            clear_return(result);
            publish(result, std::make_unique<Value>(current, std::make_shared<diagram::Document>()), "diagram.document");
            break;
        case Operation::create_settings: {
            clear_return(result);
            diagram::Settings settings{GETINT(args[0]), GETINT(args[1]) != 0};
            if (settings.seed < 1 || settings.seed > 2147483647)
                throw diagram::Error({-1, "layout_settings", "", "seed is outside 1..2147483647"});
            publish(result, std::make_unique<Value>(current, settings), "diagram.layout_settings");
            break;
        }
        case Operation::create_dot:
        case Operation::create_neato: {
            const bool neato = operation == Operation::create_neato;
            clear_return(result);
            publish(result, std::make_unique<Value>(current, neato ? "neato" : "dot", neato ? 15 : 1),
                    neato ? "diagram.neato_positioner" : "diagram.dot_positioner");
            break;
        }
        case Operation::create_preferred: {
            clear_return(result);
            diagram::Preference request{input(args[0], diagram::preferred_position_name, 256),
                                        {GETFLOAT(args[1]), GETFLOAT(args[2])}, GETFLOAT(args[3])};
            diagram::validate_preference(request);
            publish(result, std::make_unique<Value>(current, std::move(request)), "diagram.preferred_positioner");
            break;
        }
        case Operation::create_positions: {
            clear_return(result);
            auto model = resource(args[0], Kind::layout_input).layout_input;
            const rxinteger flags = GETINT(args[2]);
            auto candidate = std::make_shared<diagram::Positions>(model, input(args[1], "positions", 256),
                flags >= 0 && flags <= 15 ? static_cast<int>(flags) : 16);
            publish_positions(result, std::move(candidate));
            break;
        }
        case Operation::add_node:
        case Operation::set_label_lines:
        case Operation::add_node_text:
        case Operation::add_node_mark:
        case Operation::set_node_drawing:
        case Operation::add_edge:
        case Operation::add_reporting_edge:
        case Operation::add_trunk:
        case Operation::rebind_edge:
        case Operation::set_edge_head:
        case Operation::set_edge_label:
        case Operation::set_edge_style:
        case Operation::set_edge_clearance:
        case Operation::add_span:
        case Operation::add_loop_span:
        case Operation::set_span_style:
        case Operation::set_span_caption_offset:
        case Operation::set_span_stroke_width:
        case Operation::add_anchored_box:
        case Operation::move:
        case Operation::pin:
        case Operation::unpin:
        case Operation::add_above:
        case Operation::add_container:
        case Operation::set_container_extent:
        case Operation::set_parent:
        case Operation::add_port:
        case Operation::pin_axis:
        case Operation::unpin_axis:
        case Operation::add_alignment:
        case Operation::add_separation:
        case Operation::add_edge_length:
        case Operation::set_movement_weight:
        case Operation::prefer_axis:
        case Operation::remove_constraint: {
            auto &document = *resource(args[0], Kind::document).document;
            diagram::Diagnostic diagnostic{0, method, "", ""};
            auto candidate = document;
            try {
                apply_edit(candidate, method, operation, args);
            } catch (const diagram::Error &error) { diagnostic = error.diagnostic; }
            const int status = diagnostic.code;
            integer(result, status);
            if (status == 0) document.commit_edit(candidate);
            document.diagnostic = std::move(diagnostic);
            break;
        }
        case Operation::set_theme:
        case Operation::set_edge_palette: {
            auto &document = *resource(args[0], Kind::document).document;
            diagram::Diagnostic diagnostic{0, method, "", ""};
            try {
                if (document.closed) throw diagram::Error({-2, method, "", "document is closed"});
                const auto colour = [&](std::size_t i) { return input(args[i], method, 7); };
                integer(result, 0);
                if (operation == Operation::set_theme)
                    document.set_theme({colour(1), colour(2), colour(3), colour(4), colour(5)});
                else document.set_edge_palette({colour(1), colour(2), colour(3)});
            } catch (const diagram::Error &error) {
                diagnostic = error.diagnostic;
                integer(result, diagnostic.code);
            }
            document.diagnostic = std::move(diagnostic);
            break;
        }
        case Operation::set_typeface:
        case Operation::set_connector_style:
        case Operation::set_connector_spacing: {
            auto &document = *resource(args[0], Kind::document).document;
            const bool spacing = operation == Operation::set_connector_spacing;
            diagram::Diagnostic diagnostic{0, method, "", ""};
            try {
                const auto value = document.closed ? std::string{} : input(args[1], method, operation == Operation::set_typeface ? 64 : (spacing ? 8 : 7));
                integer(result, 0); // Publish before changing the document preference.
                if (operation == Operation::set_typeface) document.set_typeface(value);
                else if (spacing) document.set_connector_spacing(value);
                else document.set_connector_style(value);
            } catch (const diagram::Error &error) {
                diagnostic = error.diagnostic;
                integer(result, diagnostic.code);
            }
            document.diagnostic = std::move(diagnostic);
            break;
        }
        case Operation::layout:
        case Operation::layout_view:
        case Operation::reroute:
        case Operation::refine:
        case Operation::reflow: {
            auto &document = *resource(args[0], Kind::document).document;
            const char *name = operation == Operation::layout ? "layout" : operation == Operation::reroute ? "reroute" :
                operation == Operation::refine ? "refine" : operation == Operation::layout_view ? "layout_view" : "reflow";
            std::shared_ptr<const diagram::Snapshot> snapshot;
            try {
                if (operation == Operation::layout) snapshot = diagram::layout(document);
                else if (operation == Operation::layout_view)
                    snapshot = diagram::layout_view(document, input(args[1], name, 8), {GETINT(args[2]), false});
                else if (operation == Operation::reroute) snapshot = diagram::reroute(document);
                else if (operation == Operation::refine) snapshot = diagram::refine(document);
                else {
                    if (!ISINITIALIZED(args[1]) || !ISINITIALIZED(args[2]))
                        throw diagram::Error({-1, name, "", "uninitialized input or candidate"});
                    snapshot = diagram::finish(document, resource(args[1], Kind::layout_input).layout_input,
                                                *resource(args[2], Kind::positions).positions);
                }
            }
            catch (const diagram::Error &error) { snapshot = diagram::failed_result(error.diagnostic); }
            catch (const std::bad_alloc &) { snapshot = diagram::failed_result({-4, name, "", "allocation failure"}); }
            catch (const std::exception &) { snapshot = diagram::failed_result({-3, name, "", "native backend exception"}); }
            auto diagnostic = snapshot->diagnostic;
            publish_result(result, snapshot);
            document.diagnostic = std::move(diagnostic);
            if (snapshot->diagnostic.code == 0) document.commit_result(std::move(snapshot));
            break;
        }
        case Operation::capture: {
            const auto &document = *resource(args[0], Kind::document).document;
            const auto settings = resource(args[1], Kind::settings).settings;
            publish(result, std::make_unique<Value>(current, document.capture(settings)), "diagram.layout_input");
            break;
        }
        case Operation::positioner_name:
            text(result, resource(args[0], Kind::positioner).algorithm); break;
        case Operation::positioner_capabilities:
            integer(result, resource(args[0], Kind::positioner).positioner_flags); break;
        case Operation::position: {
            const auto &positioner = resource(args[0], Kind::positioner);
            auto model = resource(args[1], Kind::layout_input).layout_input;
            if (positioner.preference)
                publish_positions(result, diagram::preferred_position(std::move(model), *positioner.preference));
            else
                publish_positions(result, diagram::position(std::move(model), positioner.algorithm));
            break;
        }
        case Operation::set_position:
        case Operation::reject_positions: {
            auto &candidate = *resource(args[0], Kind::positions).positions;
            if (candidate.diagnostic.code) { integer(result, candidate.diagnostic.code); break; }
            auto staged = candidate;
            try {
                if (operation == Operation::set_position)
                    staged.set(input(args[1], "positions.set", 256), {GETFLOAT(args[2]), GETFLOAT(args[3])});
                else staged.reject(input(args[1], "position", 256), input(args[2], "position", 4096));
            } catch (const diagram::Error &error) { staged.diagnostic = error.diagnostic; }
            integer(result, staged.diagnostic.code);
            candidate = std::move(staged);
            break;
        }
        case Operation::positions_status:
            integer(result, resource(args[0], Kind::positions).positions->diagnostic.code); break;
        case Operation::position_point: {
            const auto &candidate = *resource(args[0], Kind::positions).positions;
            const auto id = input(args[1], "positions.point", 256);
            const auto &nodes = candidate.input->nodes;
            std::size_t index = 0;
            while (index < nodes.size() && nodes[index].id != id) ++index;
            const bool available = !candidate.diagnostic.code && index < nodes.size() && candidate.assigned[index];
            array(result, available ? 2 : 0, [&](rxpa_attribute_value item, std::size_t axis) {
                const auto &point = candidate.points[index];
                SETFLOAT(item, axis ? point.y : point.x);
            });
            break;
        }
        case Operation::positions_diagnostic:
            publish_diagnostic(result, resource(args[0], Kind::positions).positions->diagnostic); break;
        case Operation::container_ids:
        case Operation::container_parents:
        case Operation::container_padding: {
            const auto &containers = resource(args[0], Kind::layout_input).layout_input->containers;
            array(result, containers.size(), [&](rxpa_attribute_value item, std::size_t i) {
                const auto &frame = containers[i];
                if (operation == Operation::container_padding) SETFLOAT(item, frame.padding);
                else if (operation == Operation::container_ids) array_text(item, frame.id);
                else array_text(item, frame.parent ? containers[*frame.parent].id : "");
            });
            break;
        }
        case Operation::edge_ids:
        case Operation::edge_source_ids:
        case Operation::edge_target_ids:
        case Operation::edge_source_ports:
        case Operation::edge_target_ports: {
            const auto &model = *resource(args[0], Kind::layout_input).layout_input;
            array(result, model.edges.size(), [&](rxpa_attribute_value item, std::size_t i) {
                const auto &edge = model.edges[i];
                switch (operation) {
                case Operation::edge_ids: array_text(item, edge.id); break;
                case Operation::edge_source_ports: array_text(item, edge.source_port); break;
                case Operation::edge_target_ports: array_text(item, edge.target_port); break;
                case Operation::edge_source_ids:
                    array_text(item, edge.source_frame ? model.containers[edge.source].id : model.nodes[edge.source].id);
                    break;
                default:
                    array_text(item, edge.target_frame ? model.containers[edge.target].id : model.nodes[edge.target].id);
                    break;
                }
            });
            break;
        }
        case Operation::edge_sources:
        case Operation::edge_targets: {
            const auto &model = *resource(args[0], Kind::layout_input).layout_input;
            std::vector<std::size_t> indices;
            for (const auto &edge : model.edges)
                if (edge.node_only()) indices.push_back(operation == Operation::edge_sources ? edge.source : edge.target);
            array(result, indices.size(), [&](rxpa_attribute_value item, std::size_t i) {
                SETINT(item, static_cast<rxinteger>(1 + indices[i]));
            });
            break;
        }
        case Operation::node_ids:
        case Operation::node_parents:
        case Operation::widths:
        case Operation::heights:
        case Operation::previous_x:
        case Operation::previous_y:
        case Operation::pin_x:
        case Operation::pin_y:
        case Operation::pinned:
        case Operation::pin_axes: {
            const auto &model = *resource(args[0], Kind::layout_input).layout_input;
            array(result, model.nodes.size(), [&](rxpa_attribute_value item, std::size_t i) {
                const auto &node = model.nodes[i];
                if (operation == Operation::node_ids) array_text(item, node.id);
                else if (operation == Operation::node_parents)
                    array_text(item, node.parent ? model.containers[*node.parent].id : "");
                else if (operation == Operation::pinned) SETINT(item, node.pin_mask() != 0);
                else if (operation == Operation::pin_axes) SETINT(item, node.pin_mask());
                else {
                    const double value = operation == Operation::widths ? node.width : operation == Operation::heights ? node.height :
                        operation == Operation::previous_x ? (model.has_previous ? node.position.x : 0) :
                        operation == Operation::previous_y ? (model.has_previous ? node.position.y : 0) :
                        operation == Operation::pin_x ? ((node.pin_mask() & 1) ? node.anchor.x : 0) :
                                                       ((node.pin_mask() & 2) ? node.anchor.y : 0);
                    SETFLOAT(item, value);
                }
            });
            break;
        }
        case Operation::document_id:
        case Operation::revision:
        case Operation::seed:
        case Operation::use_previous:
        case Operation::has_previous:
        case Operation::has_cycles: {
            const auto &model = *resource(args[0], Kind::layout_input).layout_input;
            if (operation == Operation::document_id) text(result, diagram::document_id(model));
            else integer(result, operation == Operation::revision ? model.revision : operation == Operation::seed ? model.settings.seed :
                operation == Operation::use_previous ? model.settings.use_previous : operation == Operation::has_previous ? model.has_previous : model.has_cycles);
            break;
        }
        case Operation::last_result: {
            const auto &document = *resource(args[0], Kind::document).document;
            publish_result(result, document.last_result ? document.last_result :
                    diagram::failed_result({-5, "last_result", "", "no successful layout"}));
            break;
        }
        case Operation::doc_diagnostic:
            publish_diagnostic(result, resource(args[0], Kind::document).document->diagnostic);
            break;
        case Operation::close: {
            auto &document = *resource(args[0], Kind::document).document;
            diagram::Diagnostic diagnostic{0, "close", "", ""};
            integer(result, 0); document.close(); document.diagnostic = std::move(diagnostic);
            break;
        }
        case Operation::compare_graphs: {
            std::shared_ptr<const diagram::Snapshot> comparison;
            try {
                if (!ISINITIALIZED(args[1]))
                    throw diagram::Error({-1, "compare", "", "expected a second result"});
                const auto &first = *resource(args[0], Kind::result).result;
                const auto &second = *resource(args[1], Kind::result).result;
                comparison = diagram::compare_graphs(first, second, input(args[2], "compare", 4096),
                    input(args[3], "compare", 4096), input(args[4], "compare", 4096), input(args[5], "compare", 4096));
            } catch (const diagram::Error &error) {
                comparison = diagram::failed_result(error.diagnostic);
            }
            publish_result(result, std::move(comparison));
            break;
        }
        case Operation::status: integer(result, resource(args[0], Kind::result).result->diagnostic.code); break;
        case Operation::fonts: text(result, resource(args[0], Kind::document).document->fonts()); break;
        case Operation::sample_ink:
            text(result, resource(args[0], Kind::document).document->sample_ink(input(args[1], method, 2097152)));
            break;
        case Operation::label_height: {
            const auto height = resource(args[0], Kind::document).document->label_height(input(args[1], method, 4096));
            SETFLOAT(result, height);
            break;
        }
        case Operation::label_width: {
            const auto width = resource(args[0], Kind::document).document->label_width(input(args[1], method, 4096));
            SETFLOAT(result, width);
            break;
        }
        case Operation::svg: text(result, resource(args[0], Kind::result).result->svg()); break;
        case Operation::geometry: text(result, resource(args[0], Kind::result).result->geometry); break;
        case Operation::result_diagnostic: publish_diagnostic(result, resource(args[0], Kind::result).result->diagnostic); break;
        case Operation::code: integer(result, resource(args[0], Kind::diagnostic).diagnostic.code); break;
        case Operation::operation: text(result, resource(args[0], Kind::diagnostic).diagnostic.operation); break;
        case Operation::object_id: text(result, resource(args[0], Kind::diagnostic).diagnostic.object_id); break;
        case Operation::message: text(result, resource(args[0], Kind::diagnostic).diagnostic.message); break;
        }
        SETINT(signal, SIGNAL_NONE); SETSTRING(signal, "");
    } catch (const diagram::Error &error) {
        SETINT(signal, error.diagnostic.code == -1 ? SIGNAL_INVALID_ARGUMENTS : SIGNAL_FAILURE);
        SETSTRING(signal, "invalid diagram factory or input capture");
    } catch (const std::bad_alloc &) {
        SETINT(signal, SIGNAL_FAILURE); SETSTRING(signal, "diagram allocation failure");
    } catch (...) {
        SETINT(signal, SIGNAL_FAILURE); SETSTRING(signal, "diagram native value publication failed");
    }
}
} // namespace

RXPA_PLUGIN_SESSION_WITH_HOST(legacy_session, destroy_session, enter_session,
                              leave_session, capabilities, create_session)
PROCEDURE(make_document) { (void)_numargs; dispatch(Operation::create, _arg, _return, _signal); }
#define DIAGRAM_FACTORY(name, op) \
    PROCEDURE(name) { (void)_numargs; dispatch(Operation::op, _arg, _return, _signal); }
DIAGRAM_FACTORY(make_settings, create_settings)
DIAGRAM_FACTORY(make_dot, create_dot)
DIAGRAM_FACTORY(make_neato, create_neato)
DIAGRAM_FACTORY(make_preferred, create_preferred)
DIAGRAM_FACTORY(make_positions, create_positions)
#define DIAGRAM_METHOD(name, op) \
    METHODPROCEDURE(name) { (void)_numargs; dispatch(Operation::op, _arg, _return, _signal, #op); }
DIAGRAM_METHOD(add_node, add_node)
DIAGRAM_METHOD(label_width, label_width)
DIAGRAM_METHOD(label_height, label_height)
DIAGRAM_METHOD(set_label_lines, set_label_lines)
DIAGRAM_METHOD(fonts, fonts)
DIAGRAM_METHOD(sample_ink, sample_ink)
DIAGRAM_METHOD(set_node_drawing, set_node_drawing)
DIAGRAM_METHOD(add_node_text, add_node_text)
DIAGRAM_METHOD(add_node_mark, add_node_mark)
DIAGRAM_METHOD(add_edge, add_edge)
DIAGRAM_METHOD(add_reporting_edge, add_reporting_edge)
DIAGRAM_METHOD(add_trunk, add_trunk)
DIAGRAM_METHOD(rebind_edge, rebind_edge)
DIAGRAM_METHOD(set_edge_head, set_edge_head)
DIAGRAM_METHOD(set_edge_label, set_edge_label)
DIAGRAM_METHOD(set_edge_style, set_edge_style)
DIAGRAM_METHOD(set_edge_clearance, set_edge_clearance)
DIAGRAM_METHOD(add_span, add_span)
DIAGRAM_METHOD(add_loop_span, add_loop_span)
DIAGRAM_METHOD(set_span_style, set_span_style)
DIAGRAM_METHOD(set_span_caption_offset, set_span_caption_offset)
DIAGRAM_METHOD(set_span_stroke_width, set_span_stroke_width)
DIAGRAM_METHOD(add_anchored_box, add_anchored_box)
DIAGRAM_METHOD(add_port, add_port)
DIAGRAM_METHOD(pin_axis, pin_axis)
DIAGRAM_METHOD(unpin_axis, unpin_axis)
DIAGRAM_METHOD(add_alignment, add_alignment)
DIAGRAM_METHOD(add_separation, add_separation)
DIAGRAM_METHOD(add_edge_length, add_edge_length)
DIAGRAM_METHOD(set_movement_weight, set_movement_weight)
DIAGRAM_METHOD(prefer_axis, prefer_axis)
DIAGRAM_METHOD(pin_axes, pin_axes)
DIAGRAM_METHOD(edge_ids, edge_ids)
DIAGRAM_METHOD(edge_source_ids, edge_source_ids)
DIAGRAM_METHOD(edge_target_ids, edge_target_ids)
DIAGRAM_METHOD(edge_source_ports, edge_source_ports)
DIAGRAM_METHOD(edge_target_ports, edge_target_ports)
DIAGRAM_METHOD(add_container, add_container)
DIAGRAM_METHOD(set_container_extent, set_container_extent)
DIAGRAM_METHOD(set_parent, set_parent)
DIAGRAM_METHOD(layout_document, layout)
DIAGRAM_METHOD(layout_view, layout_view)
DIAGRAM_METHOD(last_result, last_result)
DIAGRAM_METHOD(document_diagnostic, doc_diagnostic)
DIAGRAM_METHOD(close_document, close)
DIAGRAM_METHOD(result_status, status)
DIAGRAM_METHOD(compare_graphs, compare_graphs)
DIAGRAM_METHOD(result_svg, svg)
DIAGRAM_METHOD(result_geometry, geometry)
DIAGRAM_METHOD(result_diagnostic, result_diagnostic)
DIAGRAM_METHOD(diagnostic_code, code)
DIAGRAM_METHOD(diagnostic_operation, operation)
DIAGRAM_METHOD(diagnostic_object_id, object_id)
DIAGRAM_METHOD(diagnostic_message, message)
DIAGRAM_METHOD(capture_document, capture)
DIAGRAM_METHOD(reflow_document, reflow)
DIAGRAM_METHOD(reroute_document, reroute)
DIAGRAM_METHOD(refine_document, refine)
DIAGRAM_METHOD(move_node, move)
DIAGRAM_METHOD(pin_node, pin)
DIAGRAM_METHOD(unpin_node, unpin)
DIAGRAM_METHOD(add_above, add_above)
DIAGRAM_METHOD(remove_constraint, remove_constraint)
DIAGRAM_METHOD(set_connector_style, set_connector_style)
DIAGRAM_METHOD(set_connector_spacing, set_connector_spacing)
DIAGRAM_METHOD(set_theme, set_theme)
DIAGRAM_METHOD(set_edge_palette, set_edge_palette)
DIAGRAM_METHOD(set_typeface, set_typeface)
DIAGRAM_METHOD(positioner_name, positioner_name)
DIAGRAM_METHOD(positioner_capabilities, positioner_capabilities)
DIAGRAM_METHOD(native_position, position)
DIAGRAM_METHOD(set_position, set_position)
DIAGRAM_METHOD(position_point, position_point)
DIAGRAM_METHOD(reject_positions, reject_positions)
DIAGRAM_METHOD(positions_status, positions_status)
DIAGRAM_METHOD(positions_diagnostic, positions_diagnostic)
DIAGRAM_METHOD(node_ids, node_ids)
DIAGRAM_METHOD(node_parents, node_parents)
DIAGRAM_METHOD(container_ids, container_ids)
DIAGRAM_METHOD(container_parents, container_parents)
DIAGRAM_METHOD(container_padding, container_padding)
DIAGRAM_METHOD(widths, widths)
DIAGRAM_METHOD(heights, heights)
DIAGRAM_METHOD(edge_sources, edge_sources)
DIAGRAM_METHOD(edge_targets, edge_targets)
DIAGRAM_METHOD(previous_x, previous_x)
DIAGRAM_METHOD(previous_y, previous_y)
DIAGRAM_METHOD(pin_x, pin_x)
DIAGRAM_METHOD(pin_y, pin_y)
DIAGRAM_METHOD(pinned, pinned)
DIAGRAM_METHOD(input_document_id, document_id)
DIAGRAM_METHOD(input_revision, revision)
DIAGRAM_METHOD(input_seed, seed)
DIAGRAM_METHOD(input_use_previous, use_previous)
DIAGRAM_METHOD(input_has_previous, has_previous)
DIAGRAM_METHOD(input_has_cycles, has_cycles)
#endif

// RXPA's legacy registration callbacks borrow mutable-typed metadata strings.
// Adapt those declarations locally rather than changing the SDK or suppressing C++ warnings.
#define META(value) const_cast<char *>(value)
#undef ADDCLASS
#define ADDCLASS(name) ADDCLASSX(META(name), META("b"), META(".unknown"))
#undef ADDINTERFACE
#define ADDINTERFACE(name) ADDINTERFACEX(META(name), META("b"), META(".unknown"))
#undef ADDIMPLEMENTS
#undef ADDMEMBER
#undef ADDPROC
#ifdef BUILD_DLL
#define ADDIMPLEMENTS(name, interface_name) _rxpa_context->addimplements(META(name), META(interface_name))
#define ADDMEMBER(owner, kind, member, type, args) \
    _rxpa_context->addmember(META(owner), META(kind), META(member), META(type), META(args))
#define ADDPROC(func, name, option, type, args) \
    _rxpa_context->addfunc(func, META(name), META(option), META(type), META(args))
#else
#define ADDIMPLEMENTS(name, interface_name) rxpa_addimplements(META(name), META(interface_name))
#define ADDMEMBER(owner, kind, member, type, args) \
    rxpa_addmember(META(owner), META(kind), META(member), META(type), META(args))
#ifndef DECL_ONLY
#define ADDPROC(func, name, option, type, args) \
    rxpa_addfunc_for_plugin(RXPA_STRINGIFY(PLUGIN_ID), func, META(name), META(option), META(type), META(args))
#else
#define ADDPROC(func, name, option, type, args) \
    rxpa_addfunc_for_plugin(RXPA_STRINGIFY(PLUGIN_ID), nullptr, META(name), META(option), META(type), META(args))
#endif
#endif

LOADFUNCS
ADDCLASS("diagram.document");
ADDCLASS("diagram.result");
ADDCLASS("diagram.diagnostic");
ADDCLASS("diagram.layout_settings");
ADDCLASS("diagram.layout_input");
ADDCLASS("diagram.positions");
ADDINTERFACE("diagram.positioner");
ADDMETHOD("diagram.positioner", "name", ".string", "");
ADDMETHOD("diagram.positioner", "capabilities", ".int", "");
ADDMETHOD("diagram.positioner", "position", ".diagram..positions", "input=.diagram..layout_input");
ADDCLASS("diagram.dot_positioner"); ADDIMPLEMENTS("diagram.dot_positioner", "diagram.positioner");
ADDCLASS("diagram.neato_positioner"); ADDIMPLEMENTS("diagram.neato_positioner", "diagram.positioner");
ADDCLASS("diagram.preferred_positioner"); ADDIMPLEMENTS("diagram.preferred_positioner", "diagram.positioner");
ADDFACTORYPROC(make_document, "diagram.document", ".diagram..document", "");
ADDFACTORYPROC(make_settings, "diagram.layout_settings", ".diagram..layout_settings", "seed=.int,use_previous=.boolean");
ADDFACTORYPROC(make_positions, "diagram.positions", ".diagram..positions", "input=.diagram..layout_input,algorithm=.string,capabilities=.int");
ADDFACTORYPROC(make_dot, "diagram.dot_positioner", ".diagram..dot_positioner", "");
ADDFACTORYPROC(make_neato, "diagram.neato_positioner", ".diagram..neato_positioner", "");
ADDFACTORYPROC(make_preferred, "diagram.preferred_positioner", ".diagram..preferred_positioner",
               "node=.string,x=.float,y=.float,weight=.float");
ADDMETHODPROC(positioner_name, "diagram.dot_positioner", "name", ".string", "");
ADDMETHODPROC(positioner_capabilities, "diagram.dot_positioner", "capabilities", ".int", "");
ADDMETHODPROC(native_position, "diagram.dot_positioner", "position", ".diagram..positions", "input=.diagram..layout_input");
ADDMETHODPROC(positioner_name, "diagram.neato_positioner", "name", ".string", "");
ADDMETHODPROC(positioner_capabilities, "diagram.neato_positioner", "capabilities", ".int", "");
ADDMETHODPROC(native_position, "diagram.neato_positioner", "position", ".diagram..positions", "input=.diagram..layout_input");
ADDMETHODPROC(positioner_name, "diagram.preferred_positioner", "name", ".string", "");
ADDMETHODPROC(positioner_capabilities, "diagram.preferred_positioner", "capabilities", ".int", "");
ADDMETHODPROC(native_position, "diagram.preferred_positioner", "position", ".diagram..positions", "input=.diagram..layout_input");
ADDMETHODPROC(add_node, "diagram.document", "add_node", ".int", "id=.string,label=.string,width=.float,height=.float");
ADDMETHODPROC(label_width, "diagram.document", "label_width", ".float", "text=.string");
ADDMETHODPROC(label_height, "diagram.document", "label_height", ".float", "lines=.string");
ADDMETHODPROC(set_label_lines, "diagram.document", "set_label_lines", ".int", "id=.string,lines=.string");
ADDMETHODPROC(fonts, "diagram.document", "fonts", ".string", "");
ADDMETHODPROC(sample_ink, "diagram.document", "sample_ink", ".string", "svg=.string");
ADDMETHODPROC(add_node_text, "diagram.document", "add_node_text", ".int",
    "node=.string,id=.string,text=.string,x=.float,y=.float,align=.string,style=.string");
ADDMETHODPROC(add_node_mark, "diagram.document", "add_node_mark", ".int",
    "node=.string,id=.string,kind=.string,label=.string,unit=.string,value=.float,share=.float,"
    "x=.float,y=.float,outline=.string,fill=.string,stroke=.string");
ADDMETHODPROC(set_node_drawing, "diagram.document", "set_node_drawing", ".int",
    "id=.string,shape=.string,outline=.string,detail=.string,fill=.string,stroke=.string");
ADDMETHODPROC(add_port, "diagram.document", "add_port", ".int", "frame=.string,name=.string,side=.string,fraction=.float");
ADDMETHODPROC(add_trunk, "diagram.document", "add_trunk", ".int", "id=.string,edges=.string[*]");
ADDMETHODPROC(pin_axis, "diagram.document", "pin_axis", ".int", "id=.string,axis=.string,value=.float");
ADDMETHODPROC(unpin_axis, "diagram.document", "unpin_axis", ".int", "id=.string,axis=.string");
ADDMETHODPROC(add_alignment, "diagram.document", "add_alignment", ".int", "id=.string,axis=.string,first=.string,second=.string");
ADDMETHODPROC(add_separation, "diagram.document", "add_separation", ".int", "id=.string,axis=.string,first=.string,second=.string,gap=.float");
ADDMETHODPROC(add_edge_length, "diagram.document", "add_edge_length", ".int", "id=.string,edge=.string,length=.float,weight=.float");
ADDMETHODPROC(set_movement_weight, "diagram.document", "set_movement_weight", ".int", "id=.string,weight=.float");
ADDMETHODPROC(prefer_axis, "diagram.document", "prefer_axis", ".int", "id=.string,axis=.string,target=.float,weight=.float");
ADDMETHODPROC(add_container, "diagram.document", "add_container", ".int", "id=.string,label=.string,padding=.float");
ADDMETHODPROC(set_container_extent, "diagram.document", "set_container_extent", ".int",
    "id=.string,x=.float,y=.float,width=.float,height=.float");
ADDMETHODPROC(set_parent, "diagram.document", "set_parent", ".int", "child=.string,parent=.string");
ADDMETHODPROC(add_edge, "diagram.document", "add_edge", ".int", "id=.string,source=.string,source_port=.string,target=.string,target_port=.string");
ADDMETHODPROC(add_reporting_edge, "diagram.document", "add_reporting_edge", ".int", "id=.string,report=.string,manager=.string");
ADDMETHODPROC(rebind_edge, "diagram.document", "rebind_edge", ".int", "id=.string,source_port=.string,target_port=.string");
ADDMETHODPROC(set_edge_head, "diagram.document", "set_edge_head", ".int", "id=.string,head=.string");
ADDMETHODPROC(set_edge_label, "diagram.document", "set_edge_label", ".int", "id=.string,label=.string");
ADDMETHODPROC(set_edge_style, "diagram.document", "set_edge_style", ".int", "id=.string,style=.string");
ADDMETHODPROC(set_edge_clearance, "diagram.document", "set_edge_clearance", ".int", "id=.string,points=.float");
ADDMETHODPROC(add_span, "diagram.document", "add_span", ".int",
    "id=.string,source=.string,sx=.float,sy=.float,target=.string,tx=.float,ty=.float,label=.string,line=.string,head=.string");
ADDMETHODPROC(add_loop_span, "diagram.document", "add_loop_span", ".int",
    "id=.string,owner=.string,sx=.float,sy=.float,tx=.float,ty=.float,reach=.float,label=.string,line=.string,head=.string");
ADDMETHODPROC(set_span_style, "diagram.document", "set_span_style", ".int", "id=.string,style=.string,axis=.string");
ADDMETHODPROC(set_span_caption_offset, "diagram.document", "set_span_caption_offset", ".int", "id=.string,dx=.float,dy=.float");
ADDMETHODPROC(set_span_stroke_width, "diagram.document", "set_span_stroke_width", ".int", "id=.string,width=.float");
ADDMETHODPROC(add_anchored_box, "diagram.document", "add_anchored_box", ".int",
    "id=.string,owner=.string,x=.float,y=.float,width=.float,height=.float,fill=.string,stroke=.string");
ADDMETHODPROC(layout_document, "diagram.document", "layout", ".diagram..result", "");
ADDMETHODPROC(layout_view, "diagram.document", "layout_view", ".diagram..result", "engine=.string,seed=.int");
ADDMETHODPROC(last_result, "diagram.document", "last_result", ".diagram..result", "");
ADDMETHODPROC(document_diagnostic, "diagram.document", "diagnostic", ".diagram..diagnostic", "");
ADDMETHODPROC(close_document, "diagram.document", "close", ".int", "");
ADDMETHODPROC(capture_document, "diagram.document", "capture", ".diagram..layout_input", "settings=.diagram..layout_settings");
ADDMETHODPROC(reflow_document, "diagram.document", "reflow", ".diagram..result", "input=.diagram..layout_input,positions=.diagram..positions");
ADDMETHODPROC(reroute_document, "diagram.document", "reroute", ".diagram..result", "");
ADDMETHODPROC(refine_document, "diagram.document", "refine", ".diagram..result", "");
ADDMETHODPROC(move_node, "diagram.document", "move", ".int", "id=.string,dx=.float,dy=.float");
ADDMETHODPROC(pin_node, "diagram.document", "pin", ".int", "id=.string,x=.float,y=.float");
ADDMETHODPROC(unpin_node, "diagram.document", "unpin", ".int", "id=.string");
ADDMETHODPROC(add_above, "diagram.document", "add_above", ".int", "id=.string,upper=.string,lower=.string,gap=.float");
ADDMETHODPROC(remove_constraint, "diagram.document", "remove_constraint", ".int", "id=.string");
ADDMETHODPROC(set_connector_style, "diagram.document", "set_connector_style", ".int", "style=.string");
ADDMETHODPROC(set_connector_spacing, "diagram.document", "set_connector_spacing", ".int", "mode=.string");
ADDMETHODPROC(set_theme, "diagram.document", "set_theme", ".int", "canvas=.string,frame_fill=.string,frame_stroke=.string,connector=.string,text=.string");
ADDMETHODPROC(set_edge_palette, "diagram.document", "set_edge_palette", ".int", "accent=.string,muted=.string,warning=.string");
ADDMETHODPROC(set_typeface, "diagram.document", "set_typeface", ".int", "family=.string");
ADDMETHODPROC(set_position, "diagram.positions", "set", ".int", "id=.string,x=.float,y=.float");
ADDMETHODPROC(position_point, "diagram.positions", "point", ".float[*]", "id=.string");
ADDMETHODPROC(reject_positions, "diagram.positions", "reject", ".int", "object_id=.string,message=.string");
ADDMETHODPROC(positions_status, "diagram.positions", "status", ".int", "");
ADDMETHODPROC(positions_diagnostic, "diagram.positions", "diagnostic", ".diagram..diagnostic", "");
ADDMETHODPROC(node_ids, "diagram.layout_input", "node_ids", ".string[*]", "");
ADDMETHODPROC(pin_axes, "diagram.layout_input", "pin_axes", ".int[*]", "");
ADDMETHODPROC(edge_ids, "diagram.layout_input", "edge_ids", ".string[*]", "");
ADDMETHODPROC(edge_source_ids, "diagram.layout_input", "edge_source_ids", ".string[*]", "");
ADDMETHODPROC(edge_target_ids, "diagram.layout_input", "edge_target_ids", ".string[*]", "");
ADDMETHODPROC(edge_source_ports, "diagram.layout_input", "edge_source_ports", ".string[*]", "");
ADDMETHODPROC(edge_target_ports, "diagram.layout_input", "edge_target_ports", ".string[*]", "");
ADDMETHODPROC(node_parents, "diagram.layout_input", "node_parents", ".string[*]", "");
ADDMETHODPROC(container_ids, "diagram.layout_input", "container_ids", ".string[*]", "");
ADDMETHODPROC(container_parents, "diagram.layout_input", "container_parents", ".string[*]", "");
ADDMETHODPROC(container_padding, "diagram.layout_input", "container_padding", ".float[*]", "");
ADDMETHODPROC(widths, "diagram.layout_input", "widths", ".float[*]", "");
ADDMETHODPROC(heights, "diagram.layout_input", "heights", ".float[*]", "");
ADDMETHODPROC(edge_sources, "diagram.layout_input", "edge_sources", ".int[*]", "");
ADDMETHODPROC(edge_targets, "diagram.layout_input", "edge_targets", ".int[*]", "");
ADDMETHODPROC(previous_x, "diagram.layout_input", "previous_x", ".float[*]", "");
ADDMETHODPROC(previous_y, "diagram.layout_input", "previous_y", ".float[*]", "");
ADDMETHODPROC(pin_x, "diagram.layout_input", "pin_x", ".float[*]", "");
ADDMETHODPROC(pin_y, "diagram.layout_input", "pin_y", ".float[*]", "");
ADDMETHODPROC(pinned, "diagram.layout_input", "pinned", ".int[*]", "");
ADDMETHODPROC(input_document_id, "diagram.layout_input", "document_id", ".string", "");
ADDMETHODPROC(input_revision, "diagram.layout_input", "revision", ".int", "");
ADDMETHODPROC(input_seed, "diagram.layout_input", "seed", ".int", "");
ADDMETHODPROC(input_use_previous, "diagram.layout_input", "use_previous", ".boolean", "");
ADDMETHODPROC(input_has_previous, "diagram.layout_input", "has_previous", ".boolean", "");
ADDMETHODPROC(input_has_cycles, "diagram.layout_input", "has_cycles", ".boolean", "");
ADDMETHODPROC(result_status, "diagram.result", "status", ".int", "");
ADDMETHODPROC(compare_graphs, "diagram.result", "compare_graphs", ".diagram..result",
    "other=.diagram..result,title=.string,first=.string,second=.string,note=.string");
ADDMETHODPROC(result_svg, "diagram.result", "svg", ".string", "");
ADDMETHODPROC(result_geometry, "diagram.result", "geometry", ".string", "");
ADDMETHODPROC(result_diagnostic, "diagram.result", "diagnostic", ".diagram..diagnostic", "");
ADDMETHODPROC(diagnostic_code, "diagram.diagnostic", "code", ".int", "");
ADDMETHODPROC(diagnostic_operation, "diagram.diagnostic", "operation", ".string", "");
ADDMETHODPROC(diagnostic_object_id, "diagram.diagnostic", "object_id", ".string", "");
ADDMETHODPROC(diagnostic_message, "diagram.diagnostic", "message", ".string", "");
ENDLOADFUNCS
