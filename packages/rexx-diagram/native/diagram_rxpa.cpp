/* cREXX License (MIT). Direct RXPA classes; C++ owners remain VM-local. */
#include "crexxpa.h"
#include "diagram_engine.hpp"

#include <atomic>
#include <cstring>
#include <memory>
#include <new>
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

enum class Kind { document, result, diagnostic };
struct Value {
    Session *session;
    std::atomic_size_t refs{1};
    Kind kind;
    std::shared_ptr<diagram::Document> document;
    std::shared_ptr<const diagram::Snapshot> result;
    diagram::Diagnostic diagnostic;
    Value(Session *owner, std::shared_ptr<diagram::Document> data)
        : session(owner), kind(Kind::document), document(std::move(data)) { ++session->refs; }
    Value(Session *owner, std::shared_ptr<const diagram::Snapshot> data)
        : session(owner), kind(Kind::result), result(std::move(data)) { ++session->refs; }
    Value(Session *owner, diagram::Diagnostic data)
        : session(owner), kind(Kind::diagnostic), diagnostic(std::move(data)) { ++session->refs; }
    ~Value() { document.reset(); result.reset(); release_session(session); }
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

enum class Operation { create, add_node, add_edge, layout, last_result, doc_diagnostic, close,
                       status, svg, geometry, result_diagnostic, code, operation, object_id, message };
void dispatch(Operation operation, rxpa_attribute_value *args,
              rxpa_attribute_value result, rxpa_attribute_value signal) noexcept {
    try {
        if (!current) throw std::runtime_error("diagram VM session is unavailable");
        switch (operation) {
        case Operation::create:
            clear_return(result);
            publish(result, std::make_unique<Value>(current, std::make_shared<diagram::Document>()), "diagram.document");
            break;
        case Operation::add_node:
        case Operation::add_edge: {
            auto &document = *resource(args[0], Kind::document).document;
            const char *name = operation == Operation::add_node ? "add_node" : "add_edge";
            diagram::Diagnostic diagnostic{0, name, "", ""};
            auto candidate = document;
            try {
                if (operation == Operation::add_node)
                    candidate.add_node(input(args[1], name, 256), input(args[2], name, 4096), GETFLOAT(args[3]), GETFLOAT(args[4]));
                else
                    candidate.add_edge(input(args[1], name, 256), input(args[2], name, 256), input(args[3], name, 256),
                                      input(args[4], name, 256), input(args[5], name, 256));
            } catch (const diagram::Error &error) { diagnostic = error.diagnostic; }
            const int status = diagnostic.code;
            integer(result, status);
            if (status == 0) { document.nodes.swap(candidate.nodes); document.edges.swap(candidate.edges); }
            document.diagnostic = std::move(diagnostic);
            break;
        }
        case Operation::layout: {
            auto &document = *resource(args[0], Kind::document).document;
            std::shared_ptr<const diagram::Snapshot> snapshot;
            try { snapshot = diagram::layout(document); }
            catch (const diagram::Error &error) { snapshot = diagram::failed_result(error.diagnostic); }
            catch (const std::bad_alloc &) { snapshot = diagram::failed_result({-4, "layout", "", "allocation failure"}); }
            catch (const std::exception &) { snapshot = diagram::failed_result({-3, "layout", "", "native backend exception"}); }
            auto diagnostic = snapshot->diagnostic;
            publish_result(result, snapshot);
            document.diagnostic = std::move(diagnostic);
            if (snapshot->diagnostic.code == 0) document.last_result = std::move(snapshot);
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
        case Operation::status: integer(result, resource(args[0], Kind::result).result->diagnostic.code); break;
        case Operation::svg: text(result, resource(args[0], Kind::result).result->svg); break;
        case Operation::geometry: text(result, resource(args[0], Kind::result).result->geometry); break;
        case Operation::result_diagnostic: publish_diagnostic(result, resource(args[0], Kind::result).result->diagnostic); break;
        case Operation::code: integer(result, resource(args[0], Kind::diagnostic).diagnostic.code); break;
        case Operation::operation: text(result, resource(args[0], Kind::diagnostic).diagnostic.operation); break;
        case Operation::object_id: text(result, resource(args[0], Kind::diagnostic).diagnostic.object_id); break;
        case Operation::message: text(result, resource(args[0], Kind::diagnostic).diagnostic.message); break;
        }
        SETINT(signal, SIGNAL_NONE); SETSTRING(signal, "");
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
#define DIAGRAM_METHOD(name, op) \
    METHODPROCEDURE(name) { (void)_numargs; dispatch(Operation::op, _arg, _return, _signal); }
DIAGRAM_METHOD(add_node, add_node)
DIAGRAM_METHOD(add_edge, add_edge)
DIAGRAM_METHOD(layout_document, layout)
DIAGRAM_METHOD(last_result, last_result)
DIAGRAM_METHOD(document_diagnostic, doc_diagnostic)
DIAGRAM_METHOD(close_document, close)
DIAGRAM_METHOD(result_status, status)
DIAGRAM_METHOD(result_svg, svg)
DIAGRAM_METHOD(result_geometry, geometry)
DIAGRAM_METHOD(result_diagnostic, result_diagnostic)
DIAGRAM_METHOD(diagnostic_code, code)
DIAGRAM_METHOD(diagnostic_operation, operation)
DIAGRAM_METHOD(diagnostic_object_id, object_id)
DIAGRAM_METHOD(diagnostic_message, message)
#endif

// RXPA's legacy registration callbacks borrow mutable-typed metadata strings.
// Adapt those declarations locally rather than changing the SDK or suppressing C++ warnings.
#define META(value) const_cast<char *>(value)
#undef ADDCLASS
#define ADDCLASS(name) ADDCLASSX(META(name), META("b"), META(".unknown"))
#undef ADDMEMBER
#undef ADDPROC
#ifdef BUILD_DLL
#define ADDMEMBER(owner, kind, member, type, args) \
    _rxpa_context->addmember(META(owner), META(kind), META(member), META(type), META(args))
#define ADDPROC(func, name, option, type, args) \
    _rxpa_context->addfunc(func, META(name), META(option), META(type), META(args))
#else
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
ADDFACTORYPROC(make_document, "diagram.document", ".diagram..document", "");
ADDMETHODPROC(add_node, "diagram.document", "add_node", ".int", "id=.string,label=.string,width=.float,height=.float");
ADDMETHODPROC(add_edge, "diagram.document", "add_edge", ".int", "id=.string,source=.string,source_port=.string,target=.string,target_port=.string");
ADDMETHODPROC(layout_document, "diagram.document", "layout", ".diagram..result", "");
ADDMETHODPROC(last_result, "diagram.document", "last_result", ".diagram..result", "");
ADDMETHODPROC(document_diagnostic, "diagram.document", "diagnostic", ".diagram..diagnostic", "");
ADDMETHODPROC(close_document, "diagram.document", "close", ".int", "");
ADDMETHODPROC(result_status, "diagram.result", "status", ".int", "");
ADDMETHODPROC(result_svg, "diagram.result", "svg", ".string", "");
ADDMETHODPROC(result_geometry, "diagram.result", "geometry", ".string", "");
ADDMETHODPROC(result_diagnostic, "diagram.result", "diagnostic", ".diagram..diagnostic", "");
ADDMETHODPROC(diagnostic_code, "diagram.diagnostic", "code", ".int", "");
ADDMETHODPROC(diagnostic_operation, "diagram.diagnostic", "operation", ".string", "");
ADDMETHODPROC(diagnostic_object_id, "diagram.diagnostic", "object_id", ".string", "");
ADDMETHODPROC(diagnostic_message, "diagram.diagnostic", "message", ".string", "");
ENDLOADFUNCS
