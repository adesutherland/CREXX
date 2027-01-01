/* LLVM ORC lowering, relocatable object cache, and batch compiler for CREXX_RXVM_JIT=auto. */

#include "../rxsignal.h"

#if LLVM_VERSION_MAJOR >= 18
using AutoCgOptLevel = llvm::CodeGenOptLevel;
#else
using AutoCgOptLevel = llvm::CodeGenOpt::Level;
#endif

inline AutoCgOptLevel auto_select_cg_opt(int cg_opt) {
    return cg_opt <= 0 ? AutoCgOptLevel::None
         : cg_opt == 1 ? AutoCgOptLevel::Less
                       : AutoCgOptLevel::Default;
}

inline void auto_set_module_triple(llvm::Module &mod, const llvm::Triple &triple) {
#if LLVM_VERSION_MAJOR >= 21
    mod.setTargetTriple(triple);
#else
    mod.setTargetTriple(triple.str());
#endif
}

template <typename TargetT>
auto auto_create_aot_tm_impl(const TargetT *target, const llvm::Triple &tt,
                             llvm::StringRef cpu, llvm::StringRef features,
                             const llvm::TargetOptions &opts, llvm::Reloc::Model rm,
                             AutoCgOptLevel ol, int)
    -> decltype(target->createTargetMachine(tt, cpu, features, opts,
                                            rm, llvm::CodeModel::Small, ol, false)) {
    return target->createTargetMachine(tt, cpu, features, opts,
                                       rm, llvm::CodeModel::Small, ol, /*JIT=*/false);
}

template <typename TargetT>
auto auto_create_aot_tm_impl(const TargetT *target, const llvm::Triple &tt,
                             llvm::StringRef cpu, llvm::StringRef features,
                             const llvm::TargetOptions &opts, llvm::Reloc::Model rm,
                             AutoCgOptLevel ol, long)
    -> decltype(target->createTargetMachine(tt.str(), cpu, features, opts,
                                            rm, llvm::CodeModel::Small, ol, false)) {
    return target->createTargetMachine(tt.str(), cpu, features, opts,
                                       rm, llvm::CodeModel::Small, ol, /*JIT=*/false);
}

static bool auto_jit_diag_enabled() {
    const char *st_env = std::getenv("CREXX_RXVM_JIT_AUTO_STATS");
    return st_env && *st_env && std::strcmp(st_env, "0") != 0;
}

static std::unique_ptr<llvm::TargetMachine> create_aot_target_machine(
        const llvm::orc::JITTargetMachineBuilder &host_jtmb,
        AutoCgOptLevel opt_level,
        std::string *out_err = nullptr) {
    llvm::Triple tt = host_jtmb.getTargetTriple();
    std::string err;
    const llvm::Target *target = llvm::TargetRegistry::lookupTarget("", tt, err);
    if (!target) {
        if (out_err) {
            *out_err = "TargetRegistry::lookupTarget('" + tt.str() + "') failed: " +
                       (err.empty() ? std::string("target not registered") : err);
        }
        return nullptr;
    }
    llvm::TargetOptions aot_opts;
    aot_opts.FunctionSections = true;
    aot_opts.DataSections = true;
    // A CI package may be executed on a different x64 runner. The triple
    // retains the native OS and ABI, but no builder-specific ISA extensions
    // may enter an object requested by the packaging wrapper.
    const char *requested = std::getenv("CREXX_QA_FORGE_CPU");
    const bool portable = requested && *requested;
    if (portable && (std::strcmp(requested, "x86-64") != 0 ||
                     tt.getArch() != llvm::Triple::x86_64)) {
        if (out_err) *out_err = "unsupported QA Forge CPU for target " + tt.str();
        return nullptr;
    }
    const std::string cpu = portable ? "x86-64" : host_jtmb.getCPU();
    const std::string feat_str = portable ? "" : host_jtmb.getFeatures().getString();
    std::unique_ptr<llvm::TargetMachine> tm(
        auto_create_aot_tm_impl(target, tt, cpu, feat_str, aot_opts,
                                llvm::Reloc::PIC_, opt_level, 0));
    if (!tm && out_err) {
        *out_err = "Target::createTargetMachine('" + tt.str() + "') returned null";
    }
    return tm;
}

static std::unique_ptr<llvm::TargetMachine> create_wasm32_target_machine(
        AutoCgOptLevel opt_level,
        std::string *out_err = nullptr) {
    if (!wasm32_target_ready()) {
        if (out_err) *out_err = "WebAssembly LLVM target is not initialized";
        return nullptr;
    }
    llvm::Triple tt("wasm32-unknown-emscripten");
    std::string err;
    const llvm::Target *target = llvm::TargetRegistry::lookupTarget("", tt, err);
    if (!target) {
        if (out_err) {
            *out_err = "TargetRegistry::lookupTarget('wasm32-unknown-emscripten') failed: " +
                       (err.empty() ? std::string("target not registered") : err);
        }
        return nullptr;
    }
    llvm::TargetOptions wasm_opts;
    wasm_opts.FunctionSections = true;
    wasm_opts.DataSections = true;
    std::unique_ptr<llvm::TargetMachine> tm(
        auto_create_aot_tm_impl(
            target, tt, "generic",
            "+bulk-memory,+mutable-globals,+nontrapping-fptoint,+sign-ext",
            wasm_opts, llvm::Reloc::Static, opt_level, 0));
    if (!tm && out_err) {
        *out_err = "Target::createTargetMachine('wasm32-unknown-emscripten') returned null";
    }
    return tm;
}

struct AutoJitSession {
    std::unique_ptr<llvm::TargetMachine> tm{};
    std::unique_ptr<llvm::TargetMachine> tm_fast{};
    std::unique_ptr<llvm::orc::LLJIT> jit{};
    uint64_t next_batch_id = 0;
    int cg_opt = 1;

    AutoJitSession() = default;
    AutoJitSession(const AutoJitSession &) = delete;
    AutoJitSession &operator=(const AutoJitSession &) = delete;
};

struct AutoHash128 {
    uint64_t lo = UINT64_C(0xcbf29ce484222325);
    uint64_t hi = UINT64_C(0x84222325cbf29ce4);

    void update(const void *data, size_t len) {
        const auto *bytes = static_cast<const unsigned char *>(data);
        for (size_t i = 0; i < len; ++i) {
            uint64_t b = bytes[i];
            lo ^= b;
            lo *= UINT64_C(0x100000001b3);
            hi ^= (b + (lo >> 32));
            hi *= UINT64_C(0x9e3779b97f4a7c15);
        }
    }

    template <typename T>
    void pod(const T &v) {
        update(&v, sizeof(T));
    }

    void str(llvm::StringRef s) {
        uint64_t l = s.size();
        pod(l);
        if (l) update(s.data(), s.size());
    }
};

static void hash_proc_desc(AutoHash128 &h,
                           const rxvm_auto_proc_desc &d,
                           const std::vector<uint8_t> &direct_callee_ok,
                           const uint8_t *callee_overrides_num) {
    h.pod(d.proc_id);
    h.pod(d.start_pc);
    h.pod(d.bytecode_span);
    h.pod(d.owned_locals);
    h.pod(d.globals_count);
    h.pod(d.arg_reg);
    h.pod(d.min_args);
    h.pod(d.min_written_args);
    h.pod(d.nominal_slots);
    h.pod(d.needs_warm_frame);
    h.pod(d.pure_int_return);
    h.pod(d.small_inlineable);
    h.pod(d.has_explicit_deopt);
    h.pod(d.has_guard_tokens);
    h.pod(d.memo_kind);
    h.pod(d.memo_bucket_mask);
    h.pod(d.overrides_num_ctx);
    if (d.overrides_num_ctx) {
        h.pod(d.init_num_lo);
        h.pod(d.init_num_hi);
    }
    h.update(d.param_kinds, sizeof(d.param_kinds));
    if (d.reg_flags && d.nominal_slots) {
        h.update(d.reg_flags, d.nominal_slots);
    }
    if (d.slot_write_buckets && d.nominal_slots) {
        h.update(d.slot_write_buckets, d.nominal_slots);
    }
    for (uint32_t r = 0; r < d.nominal_slots; ++r) {
        uint8_t has_fixed = (d.fixed_slot_ptrs && d.fixed_slot_ptrs[r] != nullptr) ? 1u : 0u;
        h.pod(has_fixed);
    }
    h.pod(d.inst_count);
    for (uint32_t k = 0; k < d.inst_count; ++k) {
        const auto &ins = d.insts[k];
        h.pod(ins.op);
        h.pod(ins.subop);
        h.pod(ins.flags);
        h.pod(ins.pc);
        h.pod(ins.r0);
        h.pod(ins.r1);
        h.pod(ins.r2);
        h.pod(ins.r3);
        h.pod(ins.target0);
        h.pod(ins.target1);
        h.pod(ins.imm);
        h.pod(ins.str_len);
        h.pod(ins.cpool_off);
        h.pod(ins.aux);
        if (ins.str_ptr && ins.str_len <= 16u &&
            (ins.op == AUTO_OP_SEQ_CONST || ins.op == AUTO_OP_REQ_FAST_CONST)) {
            h.update(ins.str_ptr, ins.str_len);
        }
        if (ins.op == AUTO_OP_CALL_DIRECT) {
            uint8_t dl = (ins.aux < direct_callee_ok.size()) ? direct_callee_ok[ins.aux] : 0u;
            uint8_t ov = (callee_overrides_num && ins.aux < RXVM_AUTO_MAX_PROCS)
                ? callee_overrides_num[ins.aux] : 0u;
            h.pod(dl);
            h.pod(ov);
        }
    }
    h.pod(d.jump_table_count);
    for (uint32_t j = 0; j < d.jump_table_count; ++j) {
        const auto &jt = d.jump_tables[j];
        h.pod(jt.count);
        if (jt.count) {
            h.update(jt.target_insts, jt.count * sizeof(uint32_t));
            h.update(jt.target_pcs, jt.count * sizeof(uint32_t));
        }
        h.pod(jt.is_int_switch);
        if (jt.is_int_switch) {
            h.pod(jt.default_inst);
            h.pod(jt.default_pc);
            h.pod(jt.case_count);
            if (jt.case_count) {
                h.update(jt.case_keys, jt.case_count * sizeof(int64_t));
                h.update(jt.case_target_insts, jt.case_count * sizeof(uint32_t));
                h.update(jt.case_target_pcs, jt.case_count * sizeof(uint32_t));
            }
        }
    }
}

static std::string compute_proc_cache_file(const AutoJitSession &session,
                                           const rxvm_auto_batch &batch,
                                           const rxvm_auto_proc_desc &d,
                                           const std::vector<const rxvm_auto_proc_desc *> &leaves,
                                           const std::vector<uint8_t> &direct_callee_ok,
                                           bool use_fast_cg) {
    if (!batch.cache_dir || !*batch.cache_dir) return {};
    AutoHash128 h;
    const uint32_t schema_ver = 19u;
    h.pod(schema_ver);
    h.str(LLVM_VERSION_STRING);
    h.str(session.tm->getTargetTriple().str());
    h.str(session.tm->getTargetCPU());
    h.str(session.tm->getTargetFeatureString());
    const int eff_cg_opt = use_fast_cg ? 0 : session.cg_opt;
    const int eff_ir_opt = use_fast_cg ? (batch.opt_level > 0 ? 1 : 0) : batch.opt_level;
    h.pod(eff_cg_opt);
    h.pod(eff_ir_opt);
    h.update(batch.layout, sizeof(rxvm_auto_layout));
    hash_proc_desc(h, d, direct_callee_ok, batch.callee_overrides_num);
    const uint32_t leaf_cnt = static_cast<uint32_t>(leaves.size());
    h.pod(leaf_cnt);
    for (const auto *lf : leaves) {
        hash_proc_desc(h, *lf, direct_callee_ok, batch.callee_overrides_num);
    }

    char buf[96];
    std::snprintf(buf, sizeof(buf), "/auto_p_%016llx_%016llx.o",
                  static_cast<unsigned long long>(h.hi),
                  static_cast<unsigned long long>(h.lo));
    return std::string(batch.cache_dir) + buf;
}

static void write_cache_object_atomic(const std::string &cache_file, llvm::StringRef bytes) {
    if (cache_file.empty() || bytes.empty()) return;
    auto slash = cache_file.find_last_of("/\\");
    if (slash != std::string::npos) {
        (void)llvm::sys::fs::create_directories(cache_file.substr(0, slash));
    }
    llvm::SmallString<256> tmp_path;
    int fd = -1;
    if (llvm::sys::fs::createUniqueFile(llvm::Twine(cache_file) + ".tmp%%%%%%", fd, tmp_path)) {
        return;
    }
    bool ok = true;
    {
        llvm::raw_fd_ostream out(fd, /*shouldClose=*/true);
        out.write(bytes.data(), bytes.size());
        out.flush();
        if (out.has_error()) {
            ok = false;
            out.clear_error();
        }
    }
    if (!ok || llvm::sys::fs::rename(tmp_path, cache_file)) {
        (void)llvm::sys::fs::remove(tmp_path);
    }
}

llvm::FunctionType *auto_fn_type(llvm::LLVMContext &ctx) {
    auto *i64 = llvm::Type::getInt64Ty(ctx);
    auto *ptr = llvm::PointerType::getUnqual(ctx);
    return llvm::FunctionType::get(i64, {ptr, ptr, i64, ptr, ptr, ptr, ptr}, false);
}

static bool forge_host_asan_enabled(uint32_t target_kind) {
    return (RXVM_JIT_HOST_ASAN != 0) && (target_kind == RXVM_FORGE_TARGET_NATIVE);
}

#ifndef RXVM_JIT_HOST_ASAN_VERSION_SYMBOL
#define RXVM_JIT_HOST_ASAN_VERSION_SYMBOL ""
#endif
#ifndef RXVM_JIT_HOST_ASAN_IR_CC
#define RXVM_JIT_HOST_ASAN_IR_CC ""
#endif
#ifndef RXVM_JIT_HOST_ASAN_OSX_ARCH
#define RXVM_JIT_HOST_ASAN_OSX_ARCH ""
#endif

static bool verify_module_asan_version_guard(const llvm::Module &module) {
    const llvm::StringRef expected(RXVM_JIT_HOST_ASAN_VERSION_SYMBOL);
    if (expected.empty()) {
        llvm::errs() << "ERROR: RXForge ASan build could not determine the host toolchain "
                        "__asan_version_mismatch_check ABI symbol.\n";
        return false;
    }
    llvm::StringRef observed{};
    for (const llvm::Function &fn : module) {
        if (fn.getName().starts_with("__asan_version_mismatch_check") && !fn.use_empty()) {
            observed = fn.getName();
            if (observed == expected) return true;
        }
    }
    llvm::errs() << "ERROR: RXForge ASan runtime ABI mismatch: LLVM pass emitted '"
                 << (observed.empty() ? llvm::StringRef("<none>") : observed)
                 << "' while host toolchain requires '" << expected << "'.\n";
    return false;
}

static void write_portable_llvm_ir(const llvm::Module &module, llvm::raw_ostream &out) {
    /* LLVM 22+ prints IEEE-754 hex float literals as f0x<16-hex-digits>, while
     * Clang 16..21 -x ir expects 0x<16-hex-digits>. Normalize outside quotes. */
    std::string ir;
    {
        llvm::raw_string_ostream s(ir);
        module.print(s, nullptr);
    }
    const size_t n = ir.size();
    bool in_quotes = false;
    size_t i = 0;
    auto is_hex16 = [&](size_t pos) -> bool {
        if (pos + 16 > n) return false;
        for (size_t k = 0; k < 16; ++k) {
            const unsigned char ch = static_cast<unsigned char>(ir[pos + k]);
            if (!std::isxdigit(ch)) return false;
        }
        if (pos + 16 < n) {
            const unsigned char after = static_cast<unsigned char>(ir[pos + 16]);
            if (std::isalnum(after) || after == '_') return false;
        }
        return true;
    };
    while (i < n) {
        const char c = ir[i];
        if (c == '"') {
            size_t bs = 0;
            size_t p = i;
            while (p > 0 && ir[p - 1] == '\\') { bs++; p--; }
            if ((bs & 1u) == 0u) in_quotes = !in_quotes;
            out << c;
            ++i;
            continue;
        }
        if (!in_quotes && c == ' ' && i + 22 <= n &&
            std::memcmp(ir.data() + i, " nocreateundeforpoison", 22) == 0 &&
            (i + 22 == n || ir[i + 22] == ' ' || ir[i + 22] == '}')) {
            i += 22;
            continue;
        }
        if (!in_quotes && c == 'f' && i > 0 && i + 19 <= n &&
            ir[i + 1] == '0' && (ir[i + 2] == 'x' || ir[i + 2] == 'X')) {
            const char prev = ir[i - 1];
            if ((prev == ' ' || prev == '\t' || prev == ',' || prev == '[' || prev == '(') &&
                is_hex16(i + 3)) {
                ++i; /* drop leading 'f' before 0x<16-hex> */
                continue;
            }
        }
        out << c;
        ++i;
    }
}

static bool compile_ir_with_host_asan_cc(const llvm::Module &module,
                                         const char *output_object_path,
                                         int opt_level) {
    const llvm::StringRef cc_path(RXVM_JIT_HOST_ASAN_IR_CC);
    if (cc_path.empty() || !output_object_path || !*output_object_path) return false;

    llvm::SmallString<256> parent_dir(output_object_path);
    llvm::sys::path::remove_filename(parent_dir);
    if (!parent_dir.empty()) {
        if (std::error_code dir_ec = llvm::sys::fs::create_directories(parent_dir)) {
            llvm::errs() << "ERROR: rxforge failed writing '" << output_object_path
                         << "': " << dir_ec.message() << '\n';
            return false;
        }
    }

    llvm::SmallString<256> ll_path;
    int ll_fd = -1;
    if (std::error_code ll_ec = llvm::sys::fs::createUniqueFile(
            llvm::Twine(output_object_path) + ".asan%%%%%%.ll", ll_fd, ll_path)) {
        llvm::errs() << "ERROR: rxforge failed writing '" << output_object_path
                     << "': " << ll_ec.message() << '\n';
        return false;
    }
    {
        llvm::raw_fd_ostream ll_out(ll_fd, /*shouldClose=*/true);
        write_portable_llvm_ir(module, ll_out);
        ll_out.flush();
        if (ll_out.has_error()) {
            std::error_code io_ec = ll_out.error();
            ll_out.clear_error();
            (void)llvm::sys::fs::remove(ll_path);
            llvm::errs() << "ERROR: rxforge failed writing '" << output_object_path
                         << "': " << io_ec.message() << '\n';
            return false;
        }
    }

    llvm::SmallString<256> tmp_obj;
    int obj_fd = -1;
    if (std::error_code tmp_ec = llvm::sys::fs::createUniqueFile(
            llvm::Twine(output_object_path) + ".tmp%%%%%%.o", obj_fd, tmp_obj)) {
        (void)llvm::sys::fs::remove(ll_path);
        llvm::errs() << "ERROR: rxforge failed writing '" << output_object_path
                     << "': " << tmp_ec.message() << '\n';
        return false;
    }
#ifdef _WIN32
    ::_close(obj_fd);
#else
    ::close(obj_fd);
#endif

    const char *opt_flag = (opt_level <= 0) ? "-O0" : (opt_level == 1) ? "-O1" : "-O2";
    llvm::SmallVector<llvm::StringRef, 18> args;
    args.push_back(cc_path);
#ifdef __APPLE__
    const llvm::StringRef osx_arch(RXVM_JIT_HOST_ASAN_OSX_ARCH);
    if (!osx_arch.empty()) {
        args.push_back("-arch");
        args.push_back(osx_arch);
    }
#endif
    args.push_back("-x");
    args.push_back("ir");
    args.push_back("-Wno-override-module");
    args.push_back("-c");
    args.push_back("-fPIC");
    args.push_back("-g");
    args.push_back("-fsanitize=address");
    args.push_back("-fno-omit-frame-pointer");
    args.push_back(opt_flag);
    args.push_back(ll_path.str());
    args.push_back("-o");
    args.push_back(tmp_obj.str());

    std::string err_msg;
    const int rc = llvm::sys::ExecuteAndWait(cc_path, args, std::nullopt, {}, 0, 0, &err_msg);
    (void)llvm::sys::fs::remove(ll_path);
    if (rc != 0) {
        llvm::errs() << "ERROR: RXForge host ASan IR compilation failed via '" << cc_path
                     << "' (rc=" << rc << ")";
        if (!err_msg.empty()) llvm::errs() << ": " << err_msg;
        llvm::errs() << '\n';
        (void)llvm::sys::fs::remove(tmp_obj);
        return false;
    }

    uint64_t obj_size = 0;
    if (std::error_code sz_ec = llvm::sys::fs::file_size(tmp_obj, obj_size)) {
        (void)llvm::sys::fs::remove(tmp_obj);
        llvm::errs() << "ERROR: rxforge failed writing '" << output_object_path
                     << "': " << sz_ec.message() << '\n';
        return false;
    }
    if (obj_size == 0) {
        (void)llvm::sys::fs::remove(tmp_obj);
        llvm::errs() << "ERROR: rxforge failed writing '" << output_object_path
                     << "': empty output object\n";
        return false;
    }
    if (std::error_code ren_ec = llvm::sys::fs::rename(tmp_obj, output_object_path)) {
        (void)llvm::sys::fs::remove(tmp_obj);
        llvm::errs() << "ERROR: rxforge failed writing '" << output_object_path
                     << "': " << ren_ec.message() << '\n';
        return false;
    }
    return true;
}

bool optimize_auto_module(llvm::Module &module, llvm::TargetMachine *target,
                          int opt_level, bool sanitize_address = false) {
    if (opt_level <= 0 && !sanitize_address) return true;
    if (!target) return false;
    /* Run the New Pass Manager strictly through LLVM's owning C API (LLVMRunPasses)
     * so all internal ModulePassManager/FunctionPassManager std::vector instances
     * are constructed, mutated, and destroyed inside libLLVMPasses without crossing
     * mixed ASan / non-ASan libc++ container-annotation boundaries. */
    const char *pipeline = nullptr;
    if (opt_level == 1) {
        pipeline = sanitize_address
            ? "function(mem2reg,simplifycfg),always-inline,function(mem2reg,early-cse,simplifycfg),asan"
            : "function(mem2reg,simplifycfg),always-inline,function(mem2reg,early-cse,simplifycfg)";
    } else if (opt_level >= 2) {
        pipeline = sanitize_address ? "default<O2>,asan" : "default<O2>";
    } else {
        pipeline = "asan";
    }
    LLVMPassBuilderOptionsRef opts = LLVMCreatePassBuilderOptions();
    if (!opts) return false;
    LLVMErrorRef err = LLVMRunPasses(
        llvm::wrap(&module),
        pipeline,
        reinterpret_cast<LLVMTargetMachineRef>(target),
        opts);
    LLVMDisposePassBuilderOptions(opts);
    if (err) {
        char *msg = LLVMGetErrorMessage(err);
        llvm::errs() << "ERROR: RXVM LLVMRunPasses('" << pipeline << "') failed: "
                     << (msg ? msg : "<unknown>") << '\n';
        if (msg) LLVMDisposeErrorMessage(msg);
        return false;
    }
    return true;
}

static std::string auto_proc_sym(uint32_t proc_id) {
    return "rxvm_auto_p_" + std::to_string(proc_id);
}

static_assert(offsetof(rxvm_auto_runtime_abi, pending) ==
                  RXVM_AUTO_ABI_PTR_BASE_OFFSET + 0u * sizeof(void *),
              "rxvm_auto_runtime_abi::pending slot");
static_assert(offsetof(rxvm_auto_runtime_abi, omitted_arg_cell) ==
                  RXVM_AUTO_ABI_PTR_BASE_OFFSET + 1u * sizeof(void *),
              "rxvm_auto_runtime_abi::omitted_arg_cell slot");
static_assert(offsetof(rxvm_auto_runtime_abi, proc_entries) ==
                  RXVM_AUTO_ABI_PTR_BASE_OFFSET + 2u * sizeof(void *),
              "rxvm_auto_runtime_abi::proc_entries slot");
static_assert(offsetof(rxvm_auto_runtime_abi, warm_frames) ==
                  RXVM_AUTO_ABI_PTR_BASE_OFFSET + (2u + 1u * RXVM_AUTO_MAX_PROCS) * sizeof(void *),
              "rxvm_auto_runtime_abi::warm_frames slot");
static_assert(offsetof(rxvm_auto_runtime_abi, fixed_slots) ==
                  RXVM_AUTO_ABI_PTR_BASE_OFFSET + (2u + 2u * RXVM_AUTO_MAX_PROCS) * sizeof(void *),
              "rxvm_auto_runtime_abi::fixed_slots slot");
static_assert(offsetof(rxvm_auto_runtime_abi, proc_cpools) ==
                  RXVM_AUTO_ABI_PTR_BASE_OFFSET + (2u + 3u * RXVM_AUTO_MAX_PROCS) * sizeof(void *),
              "rxvm_auto_runtime_abi::proc_cpools slot");
static_assert(offsetof(rxvm_auto_runtime_abi, memo_tables) ==
                  RXVM_AUTO_ABI_PTR_BASE_OFFSET + (2u + 4u * RXVM_AUTO_MAX_PROCS) * sizeof(void *),
              "rxvm_auto_runtime_abi::memo_tables slot");
static_assert(offsetof(rxvm_auto_runtime_abi, extra_args) ==
                  RXVM_AUTO_ABI_PTR_BASE_OFFSET + (2u + 5u * RXVM_AUTO_MAX_PROCS) * sizeof(void *),
              "rxvm_auto_runtime_abi::extra_args slot");

struct AutoProcLower {
    static constexpr uint8_t kKindNone    = 0u;
    static constexpr uint8_t kKindInt64   = 1u;
    static constexpr uint8_t kKindFloat64 = 2u;
    static constexpr uint8_t kKindDecFast = 3u;
    static constexpr uint8_t kKindSso     = 4u;
    static constexpr uint8_t kKindCStr    = 5u;
    static constexpr uint8_t kKindStr     = 6u;
    static constexpr uint8_t kKindBin     = 7u;
    static constexpr uint8_t kKindObj     = 8u;
    static constexpr uint8_t kKindDecHeap = 9u;
    static constexpr uint8_t kKindRef     = 10u;

    static constexpr uint8_t kValFlagBinCursor     = 0x02u;
    static constexpr uint8_t kValFlagOverwriteSlow = 0x0Cu;
    static constexpr uint8_t kValFlagRxpaSignal    = 0x10u;
    static constexpr uint8_t kValFlagCowShared     = 0x20u;
    static constexpr uint8_t kValFlagPersistent    = 0x40u;

    llvm::Module &mod;
    llvm::LLVMContext &ctx;
    llvm::IRBuilder<> ir;
    llvm::MDBuilder md;
    const rxvm_auto_batch &batch;
    const rxvm_auto_layout &lay;
    const rxvm_auto_proc_desc &desc;
    llvm::Function *fn;
    llvm::Function *const *batch_fns;
    const uint8_t *direct_callee_ok;
    bool aot_hidden;
    bool forge_aot;
    llvm::StringMap<llvm::GlobalVariable *> *forge_rodata_map;

    llvm::IntegerType *i8;
    llvm::IntegerType *i16;
    llvm::IntegerType *i32;
    llvm::IntegerType *i64;
    llvm::IntegerType *word;
    llvm::Type *f64;
    llvm::PointerType *ptr;
    llvm::MDNode *hot_branch;
    llvm::MDNode *cold_branch;

    llvm::Value *rt_arg;
    llvm::Value *ret_cell_arg;
    llvm::Value *argc_arg;

    llvm::Value *fslots_base_val = nullptr;
    llvm::Value *cpool_base_val = nullptr;
    llvm::Value *wf_var = nullptr;
    llvm::Value *wf_base_var = nullptr;
    llvm::Value *wf_locs_var = nullptr;
    llvm::Value *wf_depth_var = nullptr;
    llvm::Value *inc_cd_var = nullptr;
    llvm::Value *cur_num_lo = nullptr;
    llvm::Value *cur_num_hi = nullptr;
    llvm::Value *is_mc_bool = nullptr;

    /* Memoization live entry state */
    llvm::Value *memo_tbl_val = nullptr;
    llvm::Value *memo_slot_ptr = nullptr;
    llvm::Value *memo_tag_val = nullptr;
    llvm::Value *memo_k_vals[4] = {nullptr, nullptr, nullptr, nullptr};

    /* 4-slot basic-block scalar-attribute kKindObj & (attributes, num_attributes) cache */
    static constexpr uint32_t kCachedObjSlots = 4u;
    struct CachedObjEntry {
        uint32_t reg = UINT32_MAX;
        llvm::Value *root = nullptr;
        llvm::Value *arr = nullptr;
        llvm::Value *cnt = nullptr;
    };
    CachedObjEntry cached_objs[kCachedObjSlots]{};
    uint32_t cached_obj_hand = 0u;

    std::vector<llvm::Value *> unboxed_vars{};
    std::vector<llvm::Value *> unboxed_f64_vars{};
    std::vector<llvm::Value *> slot_ptrs{};
    std::vector<uint8_t> reg_has_link{};
    std::vector<llvm::BasicBlock *> inst_blocks{};

    struct DeoptEdge {
        llvm::BasicBlock *from;
        uint32_t pc;
    };
    struct CallerDeoptEdge {
        llvm::BasicBlock *from;
        uint32_t return_pc;
        uint32_t caller_arg_base;
        uint32_t ret_reg;
    };
    std::vector<DeoptEdge> leaf_deopts{};
    std::vector<CallerDeoptEdge> caller_deopts{};
    std::vector<llvm::BasicBlock *> pc_deopt_bbs{};
    llvm::BasicBlock *sig_deopt_bbs[RXSIGNAL_MAX]{};

    AutoProcLower(llvm::Module &m, const rxvm_auto_batch &b, const rxvm_auto_proc_desc &d,
                  llvm::Function *f, llvm::Function *const *fns, const uint8_t *direct_ok,
                  bool hidden = false, bool is_forge = false,
                  llvm::StringMap<llvm::GlobalVariable *> *rodata_map = nullptr)
        : mod(m), ctx(m.getContext()), ir(ctx), md(ctx), batch(b),
          lay(*b.layout), desc(d), fn(f), batch_fns(fns), direct_callee_ok(direct_ok),
          aot_hidden(hidden), forge_aot(is_forge), forge_rodata_map(rodata_map),
          i8(ir.getInt8Ty()), i16(ir.getInt16Ty()), i32(ir.getInt32Ty()), i64(ir.getInt64Ty()),
          word(ir.getIntNTy(static_cast<unsigned>(
              (b.layout->ptr_size ? b.layout->ptr_size : static_cast<uint32_t>(sizeof(size_t))) * 8u))),
          f64(ir.getDoubleTy()),
          ptr(llvm::PointerType::getUnqual(ctx)),
          hot_branch(md.createBranchWeights(100000, 1)),
          cold_branch(md.createBranchWeights(1, 100000)),
          rt_arg(fn->getArg(0)), ret_cell_arg(fn->getArg(1)), argc_arg(fn->getArg(2)) {}

    AutoProcLower(const AutoProcLower &) = delete;
    AutoProcLower &operator=(const AutoProcLower &) = delete;

    size_t rt_ptr_slot_offset(size_t slot_idx) const {
        const size_t psize = lay.ptr_size ? static_cast<size_t>(lay.ptr_size) : sizeof(void *);
        return static_cast<size_t>(RXVM_AUTO_ABI_PTR_BASE_OFFSET) + slot_idx * psize;
    }
    size_t rt_off_pending() const { return rt_ptr_slot_offset(0u); }
    size_t rt_off_omitted_arg_cell() const { return rt_ptr_slot_offset(1u); }
    size_t rt_off_proc_entry(uint32_t id) const { return rt_ptr_slot_offset(2u + id); }
    size_t rt_off_warm_frames(uint32_t id) const {
        return rt_ptr_slot_offset(2u + 1u * static_cast<size_t>(RXVM_AUTO_MAX_PROCS) + id);
    }
    size_t rt_off_fixed_slots(uint32_t id) const {
        return rt_ptr_slot_offset(2u + 2u * static_cast<size_t>(RXVM_AUTO_MAX_PROCS) + id);
    }
    size_t rt_off_proc_cpools(uint32_t id) const {
        return rt_ptr_slot_offset(2u + 3u * static_cast<size_t>(RXVM_AUTO_MAX_PROCS) + id);
    }
    size_t rt_off_memo_tables(uint32_t id) const {
        return rt_ptr_slot_offset(2u + 4u * static_cast<size_t>(RXVM_AUTO_MAX_PROCS) + id);
    }
    size_t rt_off_extra_arg(uint32_t k) const {
        return rt_ptr_slot_offset(2u + 5u * static_cast<size_t>(RXVM_AUTO_MAX_PROCS) + k);
    }

    llvm::BasicBlock *add_bb(const char *name) {
        return llvm::BasicBlock::Create(ctx, name, fn);
    }

    llvm::Value *byte_gep(llvm::Value *base, size_t offset) {
        return ir.CreateInBoundsGEP(i8, base, llvm::ConstantInt::get(word, offset));
    }

    llvm::FunctionCallee ext_cb(const char *sym_name, llvm::FunctionType *fty) {
        auto callee = mod.getOrInsertFunction(sym_name, fty);
        if (aot_hidden) {
            if (auto *f = llvm::dyn_cast<llvm::Function>(callee.getCallee())) {
                f->setVisibility(llvm::GlobalValue::HiddenVisibility);
            }
        }
        return callee;
    }

    llvm::FunctionCallee ext_proc_fn(uint32_t callee_id) {
        if (batch_fns[callee_id]) {
            return llvm::FunctionCallee(auto_fn_type(ctx), batch_fns[callee_id]);
        }
        auto callee = mod.getOrInsertFunction(auto_proc_sym(callee_id), auto_fn_type(ctx));
        if (aot_hidden) {
            if (auto *f = llvm::dyn_cast<llvm::Function>(callee.getCallee())) {
                f->setVisibility(llvm::GlobalValue::HiddenVisibility);
            }
        }
        return callee;
    }

    bool is_unboxed(uint32_t r) const {
        return r < desc.owned_locals && desc.reg_flags && (desc.reg_flags[r] & RXVM_AUTO_REG_UNBOXED) != 0;
    }

    bool is_unboxed_f64(uint32_t r) const {
        return r < desc.owned_locals && desc.reg_flags && (desc.reg_flags[r] & RXVM_AUTO_REG_UNBOXED_F64) != 0;
    }

    bool is_any_unboxed(uint32_t r) const {
        return is_unboxed(r) || is_unboxed_f64(r);
    }

    llvm::Value *const_f64_bits(int64_t bits) {
        double d = 0.0;
        std::memcpy(&d, &bits, sizeof(double));
        return llvm::ConstantFP::get(f64, d);
    }

    void flush_num_ctx() {
        if (cur_num_lo && cur_num_hi) {
            ir.CreateStore(ir.CreateLoad(i64, cur_num_lo),
                           byte_gep(rt_arg, offsetof(rxvm_auto_runtime_abi, num_lo)));
            ir.CreateStore(ir.CreateLoad(i32, cur_num_hi),
                           byte_gep(rt_arg, offsetof(rxvm_auto_runtime_abi, num_hi)));
        }
    }

    bool is_used(uint32_t r) const {
        return r < desc.nominal_slots && desc.reg_flags && (desc.reg_flags[r] & RXVM_AUTO_REG_USED) != 0;
    }

    bool is_const_ptr(uint32_t r) const {
        return r < desc.nominal_slots && desc.reg_flags &&
               (desc.reg_flags[r] & RXVM_AUTO_REG_CONST_PTR) != 0 &&
               desc.fixed_slot_ptrs && desc.fixed_slot_ptrs[r] != nullptr;
    }

    bool is_unlinked_owned_local(uint32_t r) const {
        return r < desc.owned_locals && desc.slot_write_buckets &&
               desc.slot_write_buckets[r] == 0u;
    }

    bool open = false;

    void emit_global_epoch_bump() {
        auto *ep_ptr = byte_gep(rt_arg, offsetof(rxvm_auto_runtime_abi, global_epoch));
        auto *cur = ir.CreateLoad(i64, ep_ptr);
        ir.CreateStore(ir.CreateAdd(cur, ir.getInt64(1)), ep_ptr);
    }

    void emit_attr_bucket_bump(uint32_t bucket) {
        size_t off = offsetof(rxvm_auto_runtime_abi, epoch_buckets) + (bucket & 7u) * sizeof(uint32_t);
        auto *bp = byte_gep(rt_arg, off);
        auto *cur = ir.CreateLoad(i32, bp);
        ir.CreateStore(ir.CreateAdd(cur, ir.getInt32(1)), bp);
    }

    void emit_slot_write_epoch(uint32_t r) {
        if (r == UINT32_MAX || is_any_unboxed(r) || !desc.slot_write_buckets || r >= desc.nominal_slots)
            return;
        uint8_t wb = desc.slot_write_buckets[r];
        if (wb == 0u) return;
        if (wb == 255u) {
            emit_global_epoch_bump();
            return;
        }
        for (uint32_t b = 0; b < 8u; ++b) {
            if (wb & (1u << b)) emit_attr_bucket_bump(b);
        }
    }

    unsigned guard_signal(uint32_t pc) const {
        return desc.has_guard_tokens ? pc >> RXVM_AUTO_FAULT_PC_SHIFT : 0u;
    }

    uint32_t raw_pc(uint32_t pc) const {
        return desc.has_guard_tokens ? (pc & RXVM_AUTO_FAULT_PC_MASK) : pc;
    }

    llvm::BasicBlock *deopt_bb_for_pc(uint32_t pc) {
        llvm::BasicBlock **slot = nullptr;
        if (unsigned sig = guard_signal(pc)) {
            // Every typed exit belongs to this compact procedure's entry stub.
            assert(raw_pc(pc) == desc.start_pc);
            slot = &sig_deopt_bbs[sig];
        } else if (pc >= desc.start_pc && (pc - desc.start_pc) < pc_deopt_bbs.size()) {
            slot = &pc_deopt_bbs[pc - desc.start_pc];
        }
        if (slot && *slot) return *slot;
        auto *bb = add_bb("deopt.pc");
        leaf_deopts.push_back({bb, pc});
        if (slot) *slot = bb;
        return bb;
    }

    void branch_deopt(uint32_t pc) {
        ir.CreateBr(deopt_bb_for_pc(pc));
        ir.ClearInsertionPoint();
        open = false;
    }

    void guard_true(llvm::Value *cond, uint32_t pc) {
        auto *ok = add_bb("ok");
        ir.CreateCondBr(cond, ok, deopt_bb_for_pc(pc), hot_branch);
        ir.SetInsertPoint(ok);
        open = true;
    }

    // An unretained integer operation owns its wrapped result even on overflow.
    // A retained operation re-executes in the interpreter and writes it there.
    template <typename Store>
    void commit_integer_result(llvm::Value *ok, uint32_t pc, Store store) {
        bool replay = guard_signal(pc) == 0;
        if (replay) guard_true(ok, pc);
        store();
        if (!replay) guard_true(ok, pc);
    }

    void emit_poll(uint32_t pc) {
        auto *pend_ptr = ir.CreateLoad(ptr, byte_gep(rt_arg, rt_off_pending()));
        const unsigned pbits = lay.sig_atomic_bits
            ? static_cast<unsigned>(lay.sig_atomic_bits)
            : static_cast<unsigned>(sizeof(sig_atomic_t) * CHAR_BIT);
        auto *pend_ty = ir.getIntNTy(pbits);
        auto *val = ir.CreateLoad(pend_ty, pend_ptr);
        val->setAlignment(llvm::Align((pbits / 8u) ? (pbits / 8u) : 1u));
        val->setAtomic(llvm::AtomicOrdering::Monotonic);
        auto *clear = ir.CreateICmpEQ(val, llvm::ConstantInt::get(pend_ty, 0));
        if (!desc.has_guard_tokens) {
            guard_true(clear, pc);
            return;
        }
        // An ignored event must continue at this native successor. The
        // compact PC is only a diagnostic anchor, never a resume point.
        auto *slow = add_bb("poll.pending");
        auto *next = add_bb("poll.continue");
        ir.CreateCondBr(clear, next, slow, hot_branch);
        ir.SetInsertPoint(slow);
        auto *ty = llvm::FunctionType::get(i32, {ptr, i32, i32, i32, ptr, ptr, ptr, ptr, i64}, false);
        auto *nil = llvm::ConstantPointerNull::get(ptr);
        auto *selected = ir.CreateCall(ext_cb("rxvm_auto_cb_exec_helper", ty),
            {rt_arg, ir.getInt32(desc.proc_id), ir.getInt32(raw_pc(pc)), ir.getInt32(RXVM_AUTO_POLL_COMPACT),
             nil, nil, nil, nil, ir.getInt64(0)});
        ir.CreateCondBr(ir.CreateIsNull(selected), next, deopt_bb_for_pc(raw_pc(pc)));
        ir.SetInsertPoint(next);
        open = true;
    }

    llvm::Value *fixed_slot_ptr_of(uint32_t r) {
        if (!fslots_base_val) return llvm::ConstantPointerNull::get(ptr);
        auto *ld = ir.CreateLoad(ptr, ir.CreateConstInBoundsGEP1_64(ptr, fslots_base_val, r));
        ld->setMetadata(llvm::LLVMContext::MD_invariant_load, llvm::MDNode::get(ctx, {}));
        return ld;
    }

    llvm::Value *cpool_ptr_at(uint32_t cpool_off) {
        if (!cpool_base_val) return llvm::ConstantPointerNull::get(ptr);
        return ir.CreateConstInBoundsGEP1_64(i8, cpool_base_val, cpool_off);
    }

    llvm::Value *rodata_lit_ptr(const char *bytes, uint32_t len) {
        llvm::StringRef key(bytes ? bytes : "", len);
        if (forge_rodata_map) {
            auto it = forge_rodata_map->find(key);
            if (it != forge_rodata_map->end()) return it->second;
        }
        std::vector<uint8_t> raw(static_cast<size_t>(len) + 1u, 0u);
        if (bytes && len > 0u) std::memcpy(raw.data(), bytes, len);
        auto *arr = llvm::ConstantDataArray::get(ctx, raw);
        auto *gv = new llvm::GlobalVariable(
            mod, arr->getType(), /*isConstant=*/true,
            llvm::GlobalValue::PrivateLinkage, arr, ".rxf_lit");
        gv->setUnnamedAddr(llvm::GlobalValue::UnnamedAddr::Global);
        gv->setAlignment(llvm::Align(1));
        if (forge_rodata_map) (*forge_rodata_map)[key] = gv;
        return gv;
    }

    llvm::Value *lit_bytes_ptr(const rxvm_auto_inst &ins) {
        if (forge_aot) return rodata_lit_ptr(ins.str_ptr, ins.str_len);
        return cpool_ptr_at(ins.cpool_off);
    }

    llvm::Value *base_cell_of(uint32_t r) {
        if (r < desc.owned_locals) {
            if (!desc.needs_warm_frame) return llvm::ConstantPointerNull::get(ptr);
            auto *wb = ir.CreateLoad(ptr, wf_base_var);
            return ir.CreateLoad(ptr, ir.CreateConstInBoundsGEP1_64(ptr, wb, r));
        }
        if (desc.fixed_slot_ptrs && desc.fixed_slot_ptrs[r]) {
            return fixed_slot_ptr_of(r);
        }
        if (r == desc.arg_reg - 1 && desc.needs_warm_frame) {
            auto *wb = ir.CreateLoad(ptr, wf_base_var);
            return ir.CreateLoad(ptr, ir.CreateConstInBoundsGEP1_64(ptr, wb, r));
        }
        return llvm::ConstantPointerNull::get(ptr);
    }

    void mirror_wf_link_ptr(uint32_t r, llvm::Value *tgt) {
        if (wf_locs_var && r < desc.nominal_slots) {
            auto *wl = ir.CreateLoad(ptr, wf_locs_var);
            ir.CreateStore(tgt, ir.CreateConstInBoundsGEP1_64(ptr, wl, r));
        }
    }

    void clear_wf_link_ptr(uint32_t r) {
        if (wf_locs_var && r < desc.nominal_slots) {
            auto *wb = ir.CreateLoad(ptr, wf_base_var);
            auto *wl = ir.CreateLoad(ptr, wf_locs_var);
            auto *bc = ir.CreateLoad(ptr, ir.CreateConstInBoundsGEP1_64(ptr, wb, r));
            ir.CreateStore(bc, ir.CreateConstInBoundsGEP1_64(ptr, wl, r));
        }
    }

    void reset_slot_ptr(uint32_t r) {
        if (!is_any_unboxed(r) && !is_const_ptr(r) && r < slot_ptrs.size() && slot_ptrs[r]) {
            ir.CreateStore(base_cell_of(r), slot_ptrs[r]);
            if (r < reg_has_link.size() && reg_has_link[r]) {
                clear_wf_link_ptr(r);
            }
        }
    }

    llvm::Value *read_ptr(uint32_t r, uint32_t pc, bool check_null = false) {
        (void)check_null;
        if (is_const_ptr(r)) {
            return fixed_slot_ptr_of(r);
        }
        if (r >= slot_ptrs.size() || !slot_ptrs[r]) {
            guard_true(ir.getFalse(), raw_pc(pc));
            return llvm::ConstantPointerNull::get(ptr);
        }
        return ir.CreateLoad(ptr, slot_ptrs[r]);
    }

    llvm::Value *emit_load_cell_int(llvm::Value *cell) {
        if (lay.val_flags_offset == lay.kind_offset + 1u) {
            auto *hdr16 = ir.CreateLoad(i16, byte_gep(cell, lay.kind_offset));
            auto *k = ir.CreateTrunc(hdr16, i8);
            auto *is_i = ir.CreateICmpEQ(k, ir.getInt8(kKindInt64));
            auto *raw_i = ir.CreateLoad(i64, byte_gep(cell, lay.int_offset));
            auto *fast_v = ir.CreateSelect(is_i, raw_i, ir.getInt64(0));
            constexpr uint16_t kAltIntFlagsMask =
                static_cast<uint16_t>(kValFlagBinCursor | kValFlagRxpaSignal) << 8u;
            auto *has_alt = ir.CreateICmpNE(
                ir.CreateAnd(hdr16, ir.getInt16(kAltIntFlagsMask)), ir.getInt16(0));
            auto *need_slow = ir.CreateAnd(has_alt, ir.CreateNot(is_i));
            auto *cur_bb = ir.GetInsertBlock();
            auto *slow_bb = add_bb("geti.slow");
            auto *done_bb = add_bb("geti.done");
            ir.CreateCondBr(need_slow, slow_bb, done_bb, cold_branch);

            /* Call-free inline alternate integer read (BIN cursor or RXPA signal):
             * emitting zero external C calls preserves LLVM memory AA/CSE across
             * consecutive integer/attribute loads and keeps pure helpers leaf. */
            ir.SetInsertPoint(slow_bb);
            auto *fl = ir.CreateTrunc(ir.CreateLShr(hdr16, ir.getInt16(8)), i8);
            auto *is_bcur = ir.CreateAnd(
                ir.CreateICmpEQ(k, ir.getInt8(kKindBin)),
                ir.CreateICmpNE(ir.CreateAnd(fl, ir.getInt8(kValFlagBinCursor)), ir.getInt8(0)));
            auto *bcur_w = ir.CreateLoad(word, byte_gep(cell, lay.bin_cursor_offset));
            auto *bcur_v = ir.CreateSExtOrTrunc(bcur_w, i64);
            auto *is_sig = ir.CreateAnd(
                ir.CreateICmpNE(k, ir.getInt8(kKindDecFast)),
                ir.CreateICmpNE(ir.CreateAnd(fl, ir.getInt8(kValFlagRxpaSignal)), ir.getInt8(0)));
            auto *sig_v = ir.CreateSExt(
                ir.CreateLoad(i16, byte_gep(cell, lay.meta_i16_offset)), i64);
            auto *slow_v = ir.CreateSelect(
                is_bcur, bcur_v, ir.CreateSelect(is_sig, sig_v, ir.getInt64(0)));
            auto *slow_end = ir.GetInsertBlock();
            ir.CreateBr(done_bb);

            ir.SetInsertPoint(done_bb);
            open = true;
            auto *phi = ir.CreatePHI(i64, 2);
            phi->addIncoming(fast_v, cur_bb);
            phi->addIncoming(slow_v, slow_end);
            return phi;
        }
        auto *k = ir.CreateLoad(i8, byte_gep(cell, lay.kind_offset));
        auto *is_i = ir.CreateICmpEQ(k, ir.getInt8(kKindInt64));
        auto *raw_i = ir.CreateLoad(i64, byte_gep(cell, lay.int_offset));
        return ir.CreateSelect(is_i, raw_i, ir.getInt64(0));
    }

    llvm::Value *emit_load_cell_float(llvm::Value *cell) {
        auto *k = ir.CreateLoad(i8, byte_gep(cell, lay.kind_offset));
        auto *is_f = ir.CreateICmpEQ(k, ir.getInt8(kKindFloat64));
        auto *raw_f = ir.CreateLoad(f64, byte_gep(cell, lay.float_offset));
        return ir.CreateSelect(is_f, raw_f, llvm::ConstantFP::get(f64, 0.0));
    }

    void emit_store_header_fast(llvm::Value *cell, uint8_t kind_tag, llvm::Value *fl) {
        auto *keep_persist = ir.CreateAnd(fl, ir.getInt8(kValFlagPersistent));
        const bool is_le = fn && fn->getParent() &&
            fn->getParent()->getDataLayout().isLittleEndian();
        if (is_le && lay.val_flags_offset == lay.kind_offset + 1u &&
            lay.meta_i16_offset == lay.kind_offset + 2u) {
            auto *hdr32 = ir.CreateOr(
                ir.getInt32(kind_tag),
                ir.CreateShl(ir.CreateZExt(keep_persist, i32), ir.getInt32(8)));
            ir.CreateStore(hdr32, byte_gep(cell, lay.kind_offset));
            return;
        }
        ir.CreateStore(ir.getInt8(kind_tag), byte_gep(cell, lay.kind_offset));
        ir.CreateStore(keep_persist, byte_gep(cell, lay.val_flags_offset));
        ir.CreateStore(ir.getInt16(0), byte_gep(cell, lay.meta_i16_offset));
    }

    void emit_store_cell_int(llvm::Value *cell, llvm::Value *val, bool whole_reset = false,
                             bool allow_bin_cursor = false) {
        const char *slow_cb = allow_bin_cursor
            ? "rxvm_auto_cb_set_int_cursor_slow" : "rxvm_auto_cb_set_int_slow";
        const bool is_le = fn && fn->getParent() &&
            fn->getParent()->getDataLayout().isLittleEndian();
        if (!whole_reset && is_le && lay.val_flags_offset == lay.kind_offset + 1u) {
            constexpr uint16_t kPersistBit16 =
                static_cast<uint16_t>(kValFlagPersistent) << 8u;
            auto *hdr16 = ir.CreateLoad(i16, byte_gep(cell, lay.kind_offset));
            auto *already_i = ir.CreateICmpEQ(
                ir.CreateAnd(hdr16, ir.getInt16(static_cast<uint16_t>(~kPersistBit16))),
                ir.getInt16(kKindInt64));
            auto *same_bb = add_bb("seti.same");
            auto *chk_bb = add_bb("seti.chk");
            auto *done_s = add_bb("seti.sdone");
            ir.CreateCondBr(already_i, same_bb, chk_bb, hot_branch);

            ir.SetInsertPoint(same_bb);
            ir.CreateStore(val, byte_gep(cell, lay.int_offset));
            ir.CreateBr(done_s);

            ir.SetInsertPoint(chk_bb);
            auto *k = ir.CreateTrunc(hdr16, i8);
            auto *fl = ir.CreateTrunc(ir.CreateLShr(hdr16, ir.getInt16(8)), i8);
            auto *k_ok = ir.CreateAnd(ir.CreateICmpULE(k, ir.getInt8(kKindCStr)),
                                      ir.CreateICmpNE(k, ir.getInt8(kKindDecFast)));
            auto *fl_ok = ir.CreateICmpEQ(
                ir.CreateAnd(fl, ir.getInt8(kValFlagOverwriteSlow)), ir.getInt8(0));
            auto *fast_ok = ir.CreateAnd(k_ok, fl_ok);
            auto *fast_bb = add_bb("seti.fast");
            auto *slow_bb = add_bb("seti.slow");
            ir.CreateCondBr(fast_ok, fast_bb, slow_bb, hot_branch);

            ir.SetInsertPoint(fast_bb);
            emit_store_header_fast(cell, kKindInt64, fl);
            ir.CreateStore(val, byte_gep(cell, lay.int_offset));
            ir.CreateBr(done_s);

            ir.SetInsertPoint(slow_bb);
            auto *si_ty = llvm::FunctionType::get(ir.getVoidTy(), {ptr, ptr, i64}, false);
            ir.CreateCall(ext_cb(slow_cb, si_ty), {rt_arg, cell, val});
            ir.CreateBr(done_s);

            ir.SetInsertPoint(done_s);
            open = true;
            return;
        }
        auto *k = ir.CreateLoad(i8, byte_gep(cell, lay.kind_offset));
        auto *fl = ir.CreateLoad(i8, byte_gep(cell, lay.val_flags_offset));
        auto *k_ok = ir.CreateAnd(ir.CreateICmpULE(k, ir.getInt8(kKindCStr)),
                                  ir.CreateICmpNE(k, ir.getInt8(kKindDecFast)));
        auto *fl_ok = ir.CreateICmpEQ(
            ir.CreateAnd(fl, ir.getInt8(kValFlagOverwriteSlow)), ir.getInt8(0));
        auto *fast_ok = ir.CreateAnd(k_ok, fl_ok);
        auto *fast_bb = add_bb("seti.fast");
        auto *slow_bb = add_bb("seti.slow");
        auto *done_bb = add_bb("seti.done");
        ir.CreateCondBr(fast_ok, fast_bb, slow_bb, hot_branch);

        ir.SetInsertPoint(fast_bb);
        if (whole_reset) {
            ir.CreateStore(ir.getInt32(0), byte_gep(cell, lay.status_offset));
        }
        emit_store_header_fast(cell, kKindInt64, fl);
        ir.CreateStore(val, byte_gep(cell, lay.int_offset));
        ir.CreateBr(done_bb);

        ir.SetInsertPoint(slow_bb);
        if (whole_reset) {
            auto *sr_ty = llvm::FunctionType::get(ir.getVoidTy(), {ptr, i64}, false);
            ir.CreateCall(ext_cb("rxvm_auto_cb_store_scalar_return", sr_ty), {cell, val});
        } else {
            auto *si_ty = llvm::FunctionType::get(ir.getVoidTy(), {ptr, ptr, i64}, false);
            ir.CreateCall(ext_cb(slow_cb, si_ty), {rt_arg, cell, val});
        }
        ir.CreateBr(done_bb);

        ir.SetInsertPoint(done_bb);
        open = true;
    }

    void emit_store_cell_float(llvm::Value *cell, llvm::Value *val, bool whole_reset = false) {
        const bool is_le = fn && fn->getParent() &&
            fn->getParent()->getDataLayout().isLittleEndian();
        if (!whole_reset && is_le && lay.val_flags_offset == lay.kind_offset + 1u) {
            constexpr uint16_t kPersistBit16 =
                static_cast<uint16_t>(kValFlagPersistent) << 8u;
            auto *hdr16 = ir.CreateLoad(i16, byte_gep(cell, lay.kind_offset));
            auto *already_f = ir.CreateICmpEQ(
                ir.CreateAnd(hdr16, ir.getInt16(static_cast<uint16_t>(~kPersistBit16))),
                ir.getInt16(kKindFloat64));
            auto *same_bb = add_bb("setf.same");
            auto *chk_bb = add_bb("setf.chk");
            auto *done_s = add_bb("setf.sdone");
            ir.CreateCondBr(already_f, same_bb, chk_bb, hot_branch);

            ir.SetInsertPoint(same_bb);
            ir.CreateStore(val, byte_gep(cell, lay.float_offset));
            ir.CreateBr(done_s);

            ir.SetInsertPoint(chk_bb);
            auto *k = ir.CreateTrunc(hdr16, i8);
            auto *fl = ir.CreateTrunc(ir.CreateLShr(hdr16, ir.getInt16(8)), i8);
            auto *k_ok = ir.CreateAnd(ir.CreateICmpULE(k, ir.getInt8(kKindCStr)),
                                      ir.CreateICmpNE(k, ir.getInt8(kKindDecFast)));
            auto *fl_ok = ir.CreateICmpEQ(
                ir.CreateAnd(fl, ir.getInt8(kValFlagOverwriteSlow)), ir.getInt8(0));
            auto *fast_ok = ir.CreateAnd(k_ok, fl_ok);
            auto *fast_bb = add_bb("setf.fast");
            auto *slow_bb = add_bb("setf.slow");
            ir.CreateCondBr(fast_ok, fast_bb, slow_bb, hot_branch);

            ir.SetInsertPoint(fast_bb);
            emit_store_header_fast(cell, kKindFloat64, fl);
            ir.CreateStore(val, byte_gep(cell, lay.float_offset));
            ir.CreateBr(done_s);

            ir.SetInsertPoint(slow_bb);
            auto *sf_ty = llvm::FunctionType::get(ir.getVoidTy(), {ptr, ptr, f64}, false);
            ir.CreateCall(ext_cb("rxvm_auto_cb_set_float_slow", sf_ty), {rt_arg, cell, val});
            ir.CreateBr(done_s);

            ir.SetInsertPoint(done_s);
            open = true;
            return;
        }
        auto *k = ir.CreateLoad(i8, byte_gep(cell, lay.kind_offset));
        auto *fl = ir.CreateLoad(i8, byte_gep(cell, lay.val_flags_offset));
        auto *k_ok = ir.CreateAnd(ir.CreateICmpULE(k, ir.getInt8(kKindCStr)),
                                  ir.CreateICmpNE(k, ir.getInt8(kKindDecFast)));
        auto *fl_ok = ir.CreateICmpEQ(
            ir.CreateAnd(fl, ir.getInt8(kValFlagOverwriteSlow)), ir.getInt8(0));
        auto *fast_ok = ir.CreateAnd(k_ok, fl_ok);
        auto *fast_bb = add_bb("setf.fast");
        auto *slow_bb = add_bb("setf.slow");
        auto *done_bb = add_bb("setf.done");
        ir.CreateCondBr(fast_ok, fast_bb, slow_bb, hot_branch);

        ir.SetInsertPoint(fast_bb);
        if (whole_reset) {
            ir.CreateStore(ir.getInt32(0), byte_gep(cell, lay.status_offset));
        }
        emit_store_header_fast(cell, kKindFloat64, fl);
        ir.CreateStore(val, byte_gep(cell, lay.float_offset));
        ir.CreateBr(done_bb);

        ir.SetInsertPoint(slow_bb);
        if (whole_reset) {
            auto *sr_ty = llvm::FunctionType::get(ir.getVoidTy(), {ptr, f64}, false);
            ir.CreateCall(ext_cb("rxvm_auto_cb_store_float_return", sr_ty), {cell, val});
        } else {
            auto *sf_ty = llvm::FunctionType::get(ir.getVoidTy(), {ptr, ptr, f64}, false);
            ir.CreateCall(ext_cb("rxvm_auto_cb_set_float_slow", sf_ty), {rt_arg, cell, val});
        }
        ir.CreateBr(done_bb);

        ir.SetInsertPoint(done_bb);
        open = true;
    }

    llvm::Value *emit_load_ref_cell(llvm::Value *src) {
        auto *k = ir.CreateLoad(i8, byte_gep(src, lay.kind_offset));
        auto *raw_p = ir.CreateLoad(ptr, byte_gep(src, lay.ref_payload_offset));
        return ir.CreateSelect(ir.CreateICmpEQ(k, ir.getInt8(kKindRef)),
                               raw_p, llvm::ConstantPointerNull::get(ptr));
    }

    void emit_load_bin_view(llvm::Value *cell, llvm::Value *&out_bp, llvm::Value *&out_bl) {
        auto *k = ir.CreateLoad(i8, byte_gep(cell, lay.kind_offset));
        auto *box = ir.CreateLoad(ptr, byte_gep(cell, lay.binary_value_offset));
        auto *has_box = ir.CreateAnd(ir.CreateICmpEQ(k, ir.getInt8(kKindBin)),
                                     ir.CreateIsNotNull(box));
        auto *cur_bb = ir.GetInsertBlock();
        auto *bin_bb = add_bb("bin.ld");
        auto *done_bb = add_bb("bin.done");
        ir.CreateCondBr(has_box, bin_bb, done_bb, hot_branch);

        ir.SetInsertPoint(bin_bb);
        auto *bl_w = ir.CreateLoad(word, byte_gep(box, lay.binary_length_offset));
        auto *bl64 = ir.CreateZExtOrTrunc(bl_w, i64);
        auto *bp = byte_gep(box, lay.bin_box_data_offset);
        ir.CreateBr(done_bb);

        ir.SetInsertPoint(done_bb);
        open = true;
        auto *bp_phi = ir.CreatePHI(ptr, 2);
        bp_phi->addIncoming(llvm::ConstantPointerNull::get(ptr), cur_bb);
        bp_phi->addIncoming(bp, bin_bb);
        auto *bl_phi = ir.CreatePHI(i64, 2);
        bl_phi->addIncoming(ir.getInt64(0), cur_bb);
        bl_phi->addIncoming(bl64, bin_bb);
        out_bp = bp_phi;
        out_bl = bl_phi;
    }

    void emit_load_obj_attrs(llvm::Value *root, llvm::Value *&out_arr, llvm::Value *&out_cnt) {
        auto *k = ir.CreateLoad(i8, byte_gep(root, lay.kind_offset));
        auto *is_obj = ir.CreateICmpEQ(k, ir.getInt8(kKindObj));
        auto *cnt_w = ir.CreateLoad(word, byte_gep(root, lay.num_attributes_offset));
        auto *cnt64 = ir.CreateZExtOrTrunc(cnt_w, i64);
        auto *arr = ir.CreateLoad(ptr, byte_gep(root, lay.attributes_offset));
        out_arr = ir.CreateSelect(is_obj, arr, llvm::ConstantPointerNull::get(ptr));
        out_cnt = ir.CreateSelect(is_obj, cnt64, ir.getInt64(0));
    }

    llvm::Value *read_int(uint32_t r, uint32_t pc) {
        if (is_unboxed(r)) {
            if (r >= unboxed_vars.size() || !unboxed_vars[r]) return ir.getInt64(0);
            return ir.CreateLoad(i64, unboxed_vars[r]);
        }
        auto *cell = read_ptr(r, pc, true);
        return emit_load_cell_int(cell);
    }

    void write_int_raw(uint32_t r, llvm::Value *val, uint32_t pc, bool check_payload,
                       bool allow_bin_cursor = false) {
        (void)check_payload;
        if (is_unboxed(r)) {
            if (r < unboxed_vars.size() && unboxed_vars[r]) ir.CreateStore(val, unboxed_vars[r]);
            return;
        }
        emit_slot_write_epoch(r);
        auto *cell = read_ptr(r, pc);
        emit_store_cell_int(cell, val, false, allow_bin_cursor);
    }

    // REFVALID and REFSAME first read their inputs (possibly the result
    // register itself), then replace the whole value with a boolean.
    void write_reference_test(uint32_t r, llvm::Value *result, uint32_t pc) {
        if (is_unboxed(r)) {
            write_int_raw(r, result, pc, false);
            return;
        }
        emit_slot_write_epoch(r);
        auto *cell = read_ptr(r, pc);
        emit_store_cell_int(cell, result, true);
    }

    void write_whole_int(uint32_t r, llvm::Value *result, uint32_t pc) {
        write_reference_test(r, result, pc);
    }

    void write_whole_float(uint32_t r, llvm::Value *result, uint32_t pc) {
        if (is_unboxed_f64(r)) {
            write_float_raw(r, result, pc, false);
            return;
        }
        emit_slot_write_epoch(r);
        auto *cell = read_ptr(r, pc);
        emit_store_cell_float(cell, result, true);
    }

    llvm::Value *read_float(uint32_t r, uint32_t pc) {
        if (is_unboxed_f64(r)) {
            if (r >= unboxed_f64_vars.size() || !unboxed_f64_vars[r])
                return llvm::ConstantFP::get(f64, 0.0);
            return ir.CreateLoad(f64, unboxed_f64_vars[r]);
        }
        auto *cell = read_ptr(r, pc, true);
        return emit_load_cell_float(cell);
    }

    void write_float_raw(uint32_t r, llvm::Value *val, uint32_t pc, bool check_payload) {
        (void)check_payload;
        if (is_unboxed_f64(r)) {
            if (r < unboxed_f64_vars.size() && unboxed_f64_vars[r])
                ir.CreateStore(val, unboxed_f64_vars[r]);
            return;
        }
        emit_slot_write_epoch(r);
        auto *cell = read_ptr(r, pc);
        emit_store_cell_float(cell, val, false);
    }

    void clear_cached_obj() {
        for (uint32_t s = 0u; s < kCachedObjSlots; ++s) {
            cached_objs[s] = CachedObjEntry{};
        }
        cached_obj_hand = 0u;
    }

    void invalidate_cached_obj_reg(uint32_t r) {
        if (r == UINT32_MAX) return;
        for (uint32_t s = 0u; s < kCachedObjSlots; ++s) {
            if (cached_objs[s].reg == r) {
                cached_objs[s] = CachedObjEntry{};
            }
        }
    }

    const CachedObjEntry *find_cached_obj(uint32_t r) const {
        if (r == UINT32_MAX) return nullptr;
        for (uint32_t s = 0u; s < kCachedObjSlots; ++s) {
            if (cached_objs[s].reg == r && cached_objs[s].root != nullptr) {
                return &cached_objs[s];
            }
        }
        return nullptr;
    }

    llvm::Value *read_cached_or_ptr(uint32_t r, uint32_t pc) {
        if (const auto *ce = find_cached_obj(r)) return ce->root;
        return read_ptr(r, pc, true);
    }

    llvm::Value *select_attr(llvm::Value *root, llvm::Value *one_based, uint32_t pc,
                             uint32_t obj_reg = UINT32_MAX) {
        llvm::Value *arr = nullptr;
        llvm::Value *cnt = nullptr;
        if (const auto *ce = find_cached_obj(obj_reg)) {
            arr = ce->arr;
            cnt = ce->cnt;
        } else {
            auto *k = ir.CreateLoad(i8, byte_gep(root, lay.kind_offset));
            guard_true(ir.CreateICmpEQ(k, ir.getInt8(kKindObj)), pc);
            auto *cnt_w = ir.CreateLoad(word, byte_gep(root, lay.num_attributes_offset));
            cnt = ir.CreateZExtOrTrunc(cnt_w, i64);
            arr = ir.CreateLoad(ptr, byte_gep(root, lay.attributes_offset));
            guard_true(ir.CreateIsNotNull(arr), pc);
            if (obj_reg != UINT32_MAX) {
                uint32_t slot = UINT32_MAX;
                for (uint32_t s = 0u; s < kCachedObjSlots; ++s) {
                    if (cached_objs[s].reg == obj_reg || cached_objs[s].root == nullptr) {
                        slot = s;
                        break;
                    }
                }
                if (slot == UINT32_MAX) {
                    slot = cached_obj_hand++ & (kCachedObjSlots - 1u);
                }
                cached_objs[slot].reg = obj_reg;
                cached_objs[slot].root = root;
                cached_objs[slot].arr = arr;
                cached_objs[slot].cnt = cnt;
            }
        }
        auto *in_lo = ir.CreateICmpSGT(one_based, ir.getInt64(0));
        auto *in_hi = ir.CreateICmpULE(one_based, cnt);
        guard_true(ir.CreateAnd(in_lo, in_hi), pc);
        auto *idx = ir.CreateSub(one_based, ir.getInt64(1));
        return ir.CreateLoad(ptr, ir.CreateGEP(ptr, arr, idx));
    }

    void emit_settp(llvm::Value *cell, int64_t imm) {
        auto *st_p = byte_gep(cell, lay.status_offset);
        auto *old = ir.CreateLoad(i32, st_p);
        const uint32_t pub_writable = UINT32_C(0x7FFFFF00);
        const uint32_t req = static_cast<uint32_t>(imm) & pub_writable;
        uint32_t preserve = 0;
        if (!req) {
            preserve = UINT32_C(0x0000FCFF);
        } else {
            uint32_t rep = ((req & UINT32_C(0x00000300)) ? UINT32_C(0x00000300) : 0u) |
                           ((req & UINT32_C(0x0000FC00)) ? UINT32_C(0x0000FC00) : 0u) |
                           ((req & UINT32_C(0x00FF0000)) ? UINT32_C(0x00FF0000) : 0u) |
                           ((req & UINT32_C(0x7F000000)) ? UINT32_C(0x7F000000) : 0u);
            preserve = UINT32_C(0x000000FF) | (pub_writable & ~rep);
        }
        llvm::Value *updated = ir.CreateAnd(old, ir.getInt32(preserve));
        if (req) updated = ir.CreateOr(updated, ir.getInt32(req));
        ir.CreateStore(updated, st_p);
    }

    void emit_memo_store(llvm::Value *ret_val) {
        if (!memo_slot_ptr || !memo_tag_val) return;
        auto *has_slot = add_bb("memo.wr");
        auto *done_slot = add_bb("memo.wrdone");
        ir.CreateCondBr(ir.CreateIsNotNull(memo_slot_ptr), has_slot, done_slot);
        ir.SetInsertPoint(has_slot);
        ir.CreateStore(memo_tag_val, byte_gep(memo_slot_ptr, offsetof(rxvm_auto_memo_entry, tag_valid)));
        ir.CreateStore(memo_k_vals[0], byte_gep(memo_slot_ptr, offsetof(rxvm_auto_memo_entry, k0)));
        ir.CreateStore(memo_k_vals[1], byte_gep(memo_slot_ptr, offsetof(rxvm_auto_memo_entry, k1)));
        ir.CreateStore(memo_k_vals[2], byte_gep(memo_slot_ptr, offsetof(rxvm_auto_memo_entry, k2)));
        ir.CreateStore(memo_k_vals[3], byte_gep(memo_slot_ptr, offsetof(rxvm_auto_memo_entry, k3)));
        ir.CreateStore(ret_val, byte_gep(memo_slot_ptr, offsetof(rxvm_auto_memo_entry, val)));
        ir.CreateBr(done_slot);
        ir.SetInsertPoint(done_slot);
    }

    void emit_leave_frame() {
        auto *cd_ptr = byte_gep(rt_arg, offsetof(rxvm_auto_runtime_abi, call_depth));
        auto *cd = ir.CreateLoad(i32, cd_ptr);
        ir.CreateStore(ir.CreateSub(cd, ir.getInt32(1)), cd_ptr);

        if (!desc.needs_warm_frame) return;
        if (wf_locs_var) {
            for (uint32_t r = 0; r < reg_has_link.size(); ++r) {
                if (reg_has_link[r]) clear_wf_link_ptr(r);
            }
        }
        auto *wf = ir.CreateLoad(ptr, wf_var);
        auto *rf = ir.CreateLoad(i8, byte_gep(wf, lay.frame_ref_flags_offset));
        auto *clean_ok = add_bb("wf.clean");
        auto *clean_slow = add_bb("wf.slow");
        ir.CreateCondBr(ir.CreateICmpEQ(rf, ir.getInt8(0)), clean_ok, clean_slow, hot_branch);
        ir.SetInsertPoint(clean_slow);
        auto *rel_ty = llvm::FunctionType::get(ir.getVoidTy(), {ptr, ptr}, false);
        ir.CreateCall(ext_cb("rxvm_auto_cb_release_warm_frame_slow", rel_ty), {rt_arg, wf});
        ir.CreateBr(clean_ok);
        ir.SetInsertPoint(clean_ok);

        auto *pd_ptr = byte_gep(rt_arg, offsetof(rxvm_auto_runtime_abi, proc_depth) +
                                        static_cast<size_t>(desc.proc_id) * sizeof(uint32_t));
        auto *d = ir.CreateLoad(i32, wf_depth_var);
        ir.CreateStore(d, pd_ptr);
    }

    void emit_return_pair(llvm::Value *status_v, llvm::Value *val_v) {
        ir.CreateStore(val_v, byte_gep(rt_arg, offsetof(rxvm_auto_runtime_abi, ret_int_out)));
        ir.CreateRet(status_v);
        ir.ClearInsertionPoint();
        open = false;
    }

    llvm::Value *eval_cmp(uint8_t pred, llvm::Value *lhs, llvm::Value *rhs) {
        switch (static_cast<rxvm_auto_cmp>(pred)) {
            case AUTO_CMP_EQ: return ir.CreateICmpEQ(lhs, rhs);
            case AUTO_CMP_NE: return ir.CreateICmpNE(lhs, rhs);
            case AUTO_CMP_LT: return ir.CreateICmpSLT(lhs, rhs);
            case AUTO_CMP_LE: return ir.CreateICmpSLE(lhs, rhs);
            case AUTO_CMP_GT: return ir.CreateICmpSGT(lhs, rhs);
            case AUTO_CMP_GE: return ir.CreateICmpSGE(lhs, rhs);
        }
        return ir.getFalse();
    }

    llvm::Value *eval_fcmp(uint8_t pred, llvm::Value *lhs, llvm::Value *rhs) {
        switch (static_cast<rxvm_auto_cmp>(pred)) {
            case AUTO_CMP_EQ: return ir.CreateFCmpOEQ(lhs, rhs);
            case AUTO_CMP_NE: return ir.CreateFCmpUNE(lhs, rhs);
            case AUTO_CMP_LT: return ir.CreateFCmpOLT(lhs, rhs);
            case AUTO_CMP_LE: return ir.CreateFCmpOLE(lhs, rhs);
            case AUTO_CMP_GT: return ir.CreateFCmpOGT(lhs, rhs);
            case AUTO_CMP_GE: return ir.CreateFCmpOGE(lhs, rhs);
        }
        return ir.getFalse();
    }

    llvm::Value *emit_fmath_call(uint32_t math_op, llvm::Value *x, llvm::Value *y) {
        if (math_op == AUTO_FMATH_FABS) {
            return ir.CreateUnaryIntrinsic(llvm::Intrinsic::fabs, x);
        }
        if (math_op == AUTO_FMATH_SQRT) {
            auto *zero_f = llvm::ConstantFP::get(f64, 0.0);
            auto *nan_f = llvm::ConstantFP::getNaN(f64);
            auto *non_neg = ir.CreateFCmpOGE(x, zero_f);
            auto *safe_x = ir.CreateSelect(non_neg, x, zero_f);
            auto *sq = ir.CreateUnaryIntrinsic(llvm::Intrinsic::sqrt, safe_x);
            return ir.CreateSelect(non_neg, sq, nan_f);
        }
        auto *fm_ty = llvm::FunctionType::get(f64, {i32, f64, f64}, false);
        return ir.CreateCall(ext_cb("rxvm_auto_cb_fmath", fm_ty),
                             {ir.getInt32(math_op), x, y});
    }

    llvm::Value *eval_falu(uint8_t subop, llvm::Value *lhs, llvm::Value *rhs) {
        switch (static_cast<rxvm_auto_falu>(subop)) {
            case AUTO_FALU_ADD:  return ir.CreateFAdd(lhs, rhs);
            case AUTO_FALU_SUB:  return ir.CreateFSub(lhs, rhs);
            case AUTO_FALU_MUL:  return ir.CreateFMul(lhs, rhs);
            case AUTO_FALU_DIV:  return ir.CreateFDiv(lhs, rhs);
            case AUTO_FALU_IDIV: return emit_fmath_call(AUTO_FMATH_FIDIV, lhs, rhs);
            case AUTO_FALU_MOD:  return emit_fmath_call(AUTO_FMATH_FMOD, lhs, rhs);
            case AUTO_FALU_POW:  return emit_fmath_call(AUTO_FMATH_POW, lhs, rhs);
        }
        return llvm::ConstantFP::get(f64, 0.0);
    }

    llvm::Value *eval_alu(uint8_t subop, llvm::Value *lhs, llvm::Value *rhs, uint32_t pc,
                          llvm::Value *&overflow_ok) {
        switch (static_cast<rxvm_auto_alu>(subop)) {
            case AUTO_ALU_ADD:
            case AUTO_ALU_SUB:
            case AUTO_ALU_MUL: {
                auto intrinsic = subop == AUTO_ALU_ADD ? llvm::Intrinsic::sadd_with_overflow
                               : subop == AUTO_ALU_SUB ? llvm::Intrinsic::ssub_with_overflow
                                                       : llvm::Intrinsic::smul_with_overflow;
                auto *ov = ir.CreateBinaryIntrinsic(intrinsic, lhs, rhs);
                overflow_ok = ir.CreateNot(ir.CreateExtractValue(ov, 1));
                return ir.CreateExtractValue(ov, 0);
            }
            case AUTO_ALU_DIV:
            case AUTO_ALU_MOD: {
                auto *nz = ir.CreateICmpNE(rhs, ir.getInt64(0));
                auto *no_ov = ir.CreateOr(ir.CreateICmpNE(lhs, ir.getInt64(INT64_MIN)),
                                          ir.CreateICmpNE(rhs, ir.getInt64(-1)));
                guard_true(ir.CreateAnd(nz, no_ov), pc);
                return static_cast<rxvm_auto_alu>(subop) == AUTO_ALU_DIV
                    ? ir.CreateSDiv(lhs, rhs) : ir.CreateSRem(lhs, rhs);
            }
            case AUTO_ALU_AND: return ir.CreateAnd(lhs, rhs);
            case AUTO_ALU_OR:  return ir.CreateOr(lhs, rhs);
            case AUTO_ALU_XOR: return ir.CreateXor(lhs, rhs);
            case AUTO_ALU_SHL:
                guard_true(ir.CreateICmpULT(rhs, ir.getInt64(64)), pc);
                return ir.CreateShl(lhs, rhs);
            case AUTO_ALU_SHR:
                guard_true(ir.CreateICmpULT(rhs, ir.getInt64(64)), pc);
                return ir.CreateAShr(lhs, rhs);
            case AUTO_ALU_USHR:
                guard_true(ir.CreateICmpULT(rhs, ir.getInt64(64)), pc);
                return ir.CreateLShr(lhs, rhs);
            case AUTO_ALU_SEXT: {
                auto *lo_ok = ir.CreateICmpSGE(rhs, ir.getInt64(1));
                auto *hi_ok = ir.CreateICmpSLE(rhs, ir.getInt64(64));
                guard_true(ir.CreateAnd(lo_ok, hi_ok), pc);
                auto *sh = ir.CreateSub(ir.getInt64(64), rhs);
                return ir.CreateAShr(ir.CreateShl(lhs, sh), sh);
            }
            case AUTO_ALU_ADDW: return ir.CreateAdd(lhs, rhs);
            case AUTO_ALU_SUBW: return ir.CreateSub(lhs, rhs);
            case AUTO_ALU_MULW: return ir.CreateMul(lhs, rhs);
            case AUTO_ALU_LAND: {
                auto *b = ir.CreateAnd(ir.CreateICmpNE(lhs, ir.getInt64(0)),
                                       ir.CreateICmpNE(rhs, ir.getInt64(0)));
                return ir.CreateZExt(b, i64);
            }
            case AUTO_ALU_LOR: {
                auto *b = ir.CreateOr(ir.CreateICmpNE(lhs, ir.getInt64(0)),
                                      ir.CreateICmpNE(rhs, ir.getInt64(0)));
                return ir.CreateZExt(b, i64);
            }
        }
        return ir.getInt64(0);
    }

    llvm::Value *emit_fast_bytes_eq(llvm::Value *s_ptr, const char *lit, uint32_t len) {
        if (len == 0) return ir.getTrue();
        if (len == 1) {
            uint8_t c0 = static_cast<uint8_t>(lit[0]);
            return ir.CreateICmpEQ(ir.CreateLoad(i8, s_ptr), ir.getInt8(c0));
        }
        if (len == 2) {
            uint16_t v = 0;
            std::memcpy(&v, lit, 2);
            auto *ld = ir.CreateLoad(ir.getInt16Ty(), s_ptr);
            ld->setAlignment(llvm::Align(1));
            return ir.CreateICmpEQ(ld, ir.getInt16(v));
        }
        if (len == 3) {
            uint16_t v0 = 0;
            std::memcpy(&v0, lit, 2);
            uint8_t v2 = static_cast<uint8_t>(lit[2]);
            auto *ld0 = ir.CreateLoad(ir.getInt16Ty(), s_ptr);
            ld0->setAlignment(llvm::Align(1));
            auto *ld2 = ir.CreateLoad(i8, byte_gep(s_ptr, 2));
            return ir.CreateAnd(ir.CreateICmpEQ(ld0, ir.getInt16(v0)),
                                ir.CreateICmpEQ(ld2, ir.getInt8(v2)));
        }
        if (len <= 8) {
            uint32_t v_lo = 0, v_hi = 0;
            std::memcpy(&v_lo, lit, 4);
            std::memcpy(&v_hi, lit + (len - 4), 4);
            auto *ld_lo = ir.CreateLoad(i32, s_ptr);
            ld_lo->setAlignment(llvm::Align(1));
            if (len == 4) return ir.CreateICmpEQ(ld_lo, ir.getInt32(v_lo));
            auto *ld_hi = ir.CreateLoad(i32, byte_gep(s_ptr, len - 4));
            ld_hi->setAlignment(llvm::Align(1));
            return ir.CreateAnd(ir.CreateICmpEQ(ld_lo, ir.getInt32(v_lo)),
                                ir.CreateICmpEQ(ld_hi, ir.getInt32(v_hi)));
        }
        return nullptr;
    }

    llvm::Value *ensure_binary_cow_writable(llvm::Value *dst, llvm::Value *bp_in, uint32_t pc) {
        auto *fl = ir.CreateLoad(i8, byte_gep(dst, lay.val_flags_offset));
        auto *is_cow = ir.CreateICmpNE(ir.CreateAnd(fl, ir.getInt8(kValFlagCowShared)), ir.getInt8(0));
        auto *fast_bb = ir.GetInsertBlock();
        auto *detach_bb = llvm::BasicBlock::Create(ctx, "cow.bdetach", fn);
        auto *cont_bb = llvm::BasicBlock::Create(ctx, "cow.bcont", fn);
        ir.CreateCondBr(is_cow, detach_bb, cont_bb, cold_branch);

        ir.SetInsertPoint(detach_bb);
        auto *fty = llvm::FunctionType::get(i32, {ptr}, false);
        auto *rc = ir.CreateCall(ext_cb("rxvm_auto_cb_cow_detach_binary", fty), {dst});
        uint32_t failure = guard_signal(pc) ? RXVM_AUTO_FAULT_PC(RXSIGNAL_FAILURE, raw_pc(pc)) : pc;
        guard_true(ir.CreateICmpEQ(rc, ir.getInt32(0)), failure);
        auto *new_box = ir.CreateLoad(ptr, byte_gep(dst, lay.binary_value_offset));
        auto *bp_new = byte_gep(new_box, lay.bin_box_data_offset);
        auto *detach_end = ir.GetInsertBlock();
        ir.CreateBr(cont_bb);

        ir.SetInsertPoint(cont_bb);
        auto *phi = ir.CreatePHI(ptr, 2);
        phi->addIncoming(bp_in, fast_bb);
        phi->addIncoming(bp_new, detach_end);
        return phi;
    }

    llvm::GlobalVariable *get_pow10_u64_gv() {
        if (auto *gv = mod.getNamedGlobal("rxvm_dec_pow10_u64")) return gv;
        static const uint64_t kPow10[20] = {
            1ULL, 10ULL, 100ULL, 1000ULL, 10000ULL,
            100000ULL, 1000000ULL, 10000000ULL, 100000000ULL, 1000000000ULL,
            10000000000ULL, 100000000000ULL, 1000000000000ULL, 10000000000000ULL,
            100000000000000ULL, 1000000000000000ULL, 10000000000000000ULL,
            100000000000000000ULL, 1000000000000000000ULL, 10000000000000000000ULL
        };
        auto *init = llvm::ConstantDataArray::get(ctx, llvm::ArrayRef<uint64_t>(kPow10, 20));
        auto *gv = new llvm::GlobalVariable(
            mod, init->getType(), true, llvm::GlobalValue::InternalLinkage,
            init, "rxvm_dec_pow10_u64");
        gv->setUnnamedAddr(llvm::GlobalValue::UnnamedAddr::Global);
        gv->setAlignment(llvm::Align(8));
        return gv;
    }

    llvm::GlobalVariable *get_clz_guess_gv() {
        if (auto *gv = mod.getNamedGlobal("rxvm_dec_clz_guess")) return gv;
        static const uint8_t kGuess[64] = {
            1,  1,  1,  1,  2,  2,  2,  3,  3,  3,  4,  4,  4,  4,  5,  5,
            5,  6,  6,  6,  7,  7,  7,  7,  8,  8,  8,  9,  9,  9,  10, 10,
            10, 10, 11, 11, 11, 12, 12, 12, 13, 13, 13, 13, 14, 14, 14, 15,
            15, 15, 16, 16, 16, 16, 17, 17, 17, 18, 18, 18, 19, 19, 19, 19
        };
        auto *init = llvm::ConstantDataArray::get(ctx, llvm::ArrayRef<uint8_t>(kGuess, 64));
        auto *gv = new llvm::GlobalVariable(
            mod, init->getType(), true, llvm::GlobalValue::InternalLinkage,
            init, "rxvm_dec_clz_guess");
        gv->setUnnamedAddr(llvm::GlobalValue::UnnamedAddr::Global);
        gv->setAlignment(llvm::Align(8));
        return gv;
    }

    llvm::Value *emit_pow10_u64(llvm::Value *idx32) {
        static const uint64_t kPow10[20] = {
            1ULL, 10ULL, 100ULL, 1000ULL, 10000ULL,
            100000ULL, 1000000ULL, 10000000ULL, 100000000ULL, 1000000000ULL,
            10000000000ULL, 100000000000ULL, 1000000000000ULL, 10000000000000ULL,
            100000000000000ULL, 1000000000000000ULL, 10000000000000000ULL,
            100000000000000000ULL, 1000000000000000000ULL, 10000000000000000000ULL
        };
        if (auto *ci = llvm::dyn_cast<llvm::ConstantInt>(idx32)) {
            uint64_t idx = ci->getZExtValue();
            if (idx < 20u) return ir.getInt64(kPow10[idx]);
        }
        auto *gv = get_pow10_u64_gv();
        auto *ep = ir.CreateInBoundsGEP(gv->getValueType(), gv,
                                        {ir.getInt64(0), ir.CreateZExt(idx32, i64)});
        auto *ld = ir.CreateLoad(i64, ep);
        ld->setMetadata(llvm::LLVMContext::MD_invariant_load, llvm::MDNode::get(ctx, {}));
        return ld;
    }

    llvm::Value *emit_count_digits_u64(llvm::Value *x) {
        auto *x_nz = ir.CreateSelect(ir.CreateICmpEQ(x, ir.getInt64(0)), ir.getInt64(1), x);
        auto *lz = ir.CreateIntrinsic(llvm::Intrinsic::ctlz, {i64}, {x_nz, ir.getTrue()});
        auto *bit = ir.CreateXor(lz, ir.getInt64(63));
        auto *gv = get_clz_guess_gv();
        auto *gp = ir.CreateInBoundsGEP(gv->getValueType(), gv, {ir.getInt64(0), bit});
        auto *g_ld = ir.CreateLoad(i8, gp);
        g_ld->setMetadata(llvm::LLVMContext::MD_invariant_load, llvm::MDNode::get(ctx, {}));
        auto *g32 = ir.CreateZExt(g_ld, i32);
        auto *p10 = emit_pow10_u64(g32);
        auto *inc = ir.CreateZExt(ir.CreateICmpUGE(x, p10), i32);
        return ir.CreateAdd(g32, inc);
    }

    llvm::Value *emit_is_fast_dec(llvm::Value *cell, llvm::Value *&out_fl) {
        auto *k = ir.CreateLoad(i8, byte_gep(cell, lay.kind_offset));
        out_fl = ir.CreateLoad(i8, byte_gep(cell, lay.val_flags_offset));
        return ir.CreateAnd(
            ir.CreateICmpEQ(k, ir.getInt8(kKindDecFast)),
            ir.CreateICmpNE(ir.CreateAnd(out_fl, ir.getInt8(1)), ir.getInt8(0)));
    }

    void emit_load_fast_dec(llvm::Value *cell, llvm::Value *fl,
                            llvm::Value *&out_c, llvm::Value *&out_e32,
                            llvm::Value *&out_d32, llvm::Value *&out_neg) {
        out_c = ir.CreateLoad(i64, byte_gep(cell, lay.dec_fast_coeff_offset));
        out_e32 = ir.CreateSExt(ir.CreateLoad(i16, byte_gep(cell, lay.dec_fast_exp_offset)), i32);
        auto *dig8 = ir.CreateAnd(ir.CreateLShr(fl, ir.getInt8(1)), ir.getInt8(0x1F));
        out_d32 = ir.CreateZExt(dig8, i32);
        out_neg = ir.CreateICmpNE(
            ir.CreateAnd(fl, ir.getInt8(static_cast<int8_t>(0x80))), ir.getInt8(0));
    }

    llvm::Value *emit_v_clean_for_fast_dec(llvm::Value *cell) {
        auto *k = ir.CreateLoad(i8, byte_gep(cell, lay.kind_offset));
        auto *fl = ir.CreateLoad(i8, byte_gep(cell, lay.val_flags_offset));
        auto *not_df = ir.CreateAnd(
            ir.CreateAnd(ir.CreateICmpULE(k, ir.getInt8(kKindCStr)),
                         ir.CreateICmpNE(k, ir.getInt8(kKindDecFast))),
            ir.CreateICmpEQ(ir.CreateAnd(fl, ir.getInt8(kValFlagOverwriteSlow)), ir.getInt8(0)));
        return ir.CreateOr(ir.CreateICmpEQ(k, ir.getInt8(kKindDecFast)), not_df);
    }

    llvm::Value *emit_v_whole_clean_for_fast_dec(llvm::Value *cell) {
        return emit_v_clean_for_fast_dec(cell);
    }

    void emit_store_fast_dec(llvm::Value *cell, llvm::Value *exp16,
                             llvm::Value *dig8, llvm::Value *is_neg_i1,
                             llvm::Value *coeff64, bool reset_status = false) {
        auto *old_fl = ir.CreateLoad(i8, byte_gep(cell, lay.val_flags_offset));
        auto *keep = ir.CreateAnd(old_fl, ir.getInt8(kValFlagPersistent));
        auto *dig_bits = ir.CreateShl(ir.CreateAnd(dig8, ir.getInt8(0x1F)), ir.getInt8(1));
        auto *neg_bit = ir.CreateSelect(
            is_neg_i1, ir.getInt8(static_cast<int8_t>(0x80)), ir.getInt8(0));
        auto *new_fl = ir.CreateOr(ir.CreateOr(keep, ir.getInt8(0x01)),
                                   ir.CreateOr(dig_bits, neg_bit));
        if (reset_status) {
            ir.CreateStore(ir.getInt32(0), byte_gep(cell, lay.status_offset));
        }
        ir.CreateStore(ir.getInt8(kKindDecFast), byte_gep(cell, lay.kind_offset));
        ir.CreateStore(new_fl, byte_gep(cell, lay.val_flags_offset));
        ir.CreateStore(exp16, byte_gep(cell, lay.dec_fast_exp_offset));
        ir.CreateStore(coeff64, byte_gep(cell, lay.dec_fast_coeff_offset));
    }

    void emit_store_int_over_clean_or_fast_dec(llvm::Value *cell, llvm::Value *ival) {
        auto *old_fl = ir.CreateLoad(i8, byte_gep(cell, lay.val_flags_offset));
        auto *keep = ir.CreateAnd(old_fl, ir.getInt8(kValFlagPersistent));
        ir.CreateStore(ir.getInt8(kKindInt64), byte_gep(cell, lay.kind_offset));
        ir.CreateStore(keep, byte_gep(cell, lay.val_flags_offset));
        ir.CreateStore(ir.getInt16(0), byte_gep(cell, lay.meta_i16_offset));
        ir.CreateStore(ival, byte_gep(cell, lay.int_offset));
    }

    llvm::Value *eval_dec_cmp_i1(uint8_t dec_subop, llvm::Value *lhs_s64, llvm::Value *rhs_s64) {
        switch (static_cast<rxvm_auto_dec_subop>(dec_subop)) {
            case AUTO_DEC_EQ:  return ir.CreateICmpEQ(lhs_s64, rhs_s64);
            case AUTO_DEC_NE:  return ir.CreateICmpNE(lhs_s64, rhs_s64);
            case AUTO_DEC_GT:  return ir.CreateICmpSGT(lhs_s64, rhs_s64);
            case AUTO_DEC_GTE: return ir.CreateICmpSGE(lhs_s64, rhs_s64);
            case AUTO_DEC_LT:  return ir.CreateICmpSLT(lhs_s64, rhs_s64);
            case AUTO_DEC_LTE: return ir.CreateICmpSLE(lhs_s64, rhs_s64);
            default:           return ir.getFalse();
        }
    }

    llvm::Value *emit_fast_dec_cmp_operands(
            uint8_t dec_subop,
            llvm::Value *c1, llvm::Value *e1_32, llvm::Value *d1_32, llvm::Value *neg1,
            llvm::Value *c2, llvm::Value *e2_32, llvm::Value *d2_32, llvm::Value *neg2) {
        auto *eq_exp_bb = add_bb("dcmp.eqe");
        auto *neq_exp_bb = add_bb("dcmp.neqe");
        auto *done_bb = add_bb("dcmp.done");

        auto *eq_or_z = ir.CreateOr(
            ir.CreateICmpEQ(e1_32, e2_32),
            ir.CreateOr(ir.CreateICmpEQ(c1, ir.getInt64(0)),
                        ir.CreateICmpEQ(c2, ir.getInt64(0))));
        ir.CreateCondBr(eq_or_z, eq_exp_bb, neq_exp_bb, hot_branch);

        ir.SetInsertPoint(eq_exp_bb);
        auto *sv1 = ir.CreateSelect(neg1, ir.CreateSub(ir.getInt64(0), c1), c1);
        auto *sv2 = ir.CreateSelect(neg2, ir.CreateSub(ir.getInt64(0), c2), c2);
        auto *r_eq = eval_dec_cmp_i1(dec_subop, sv1, sv2);
        ir.CreateBr(done_bb);

        ir.SetInsertPoint(neq_exp_bb);
        auto *diff_sign = ir.CreateXor(neg1, neg2);
        auto *ae1 = ir.CreateAdd(e1_32, d1_32);
        auto *ae2 = ir.CreateAdd(e2_32, d2_32);
        auto *ae_neq = ir.CreateICmpNE(ae1, ae2);
        auto *e1_gt = ir.CreateICmpSGT(e1_32, e2_32);
        auto *raw_d = ir.CreateSelect(e1_gt, ir.CreateSub(e1_32, e2_32), ir.CreateSub(e2_32, e1_32));
        auto *clamped_d = ir.CreateSelect(ir.CreateICmpULT(raw_d, ir.getInt32(19)),
                                          raw_d, ir.getInt32(18));
        auto *p10 = emit_pow10_u64(clamped_d);
        auto *sc1 = ir.CreateSelect(e1_gt, ir.CreateMul(c1, p10), c1);
        auto *sc2 = ir.CreateSelect(e1_gt, c2, ir.CreateMul(c2, p10));
        auto *mag_sc = ir.CreateSelect(
            ir.CreateICmpUGT(sc1, sc2), ir.getInt32(1),
            ir.CreateSelect(ir.CreateICmpULT(sc1, sc2), ir.getInt32(-1), ir.getInt32(0)));
        auto *mag = ir.CreateSelect(
            ae_neq,
            ir.CreateSelect(ir.CreateICmpSGT(ae1, ae2), ir.getInt32(1), ir.getInt32(-1)),
            mag_sc);
        auto *same_s_cmp = ir.CreateSelect(neg1, ir.CreateSub(ir.getInt32(0), mag), mag);
        auto *cmp32 = ir.CreateSelect(
            diff_sign,
            ir.CreateSelect(neg1, ir.getInt32(-1), ir.getInt32(1)),
            same_s_cmp);
        auto *r_neq = eval_dec_cmp_i1(dec_subop, ir.CreateSExt(cmp32, i64), ir.getInt64(0));
        auto *neq_end = ir.GetInsertBlock();
        ir.CreateBr(done_bb);

        ir.SetInsertPoint(done_bb);
        auto *phi = ir.CreatePHI(ir.getInt1Ty(), 2);
        phi->addIncoming(r_eq, eq_exp_bb);
        phi->addIncoming(r_neq, neq_end);
        return phi;
    }

    void emit_try_inline_addsub(
            uint8_t subop, llvm::Value *v0,
            llvm::Value *c1, llvm::Value *e1_32, llvm::Value *d1_32, llvm::Value *s1,
            llvm::Value *c2, llvm::Value *e2_32, llvm::Value *d2_32, llvm::Value *s2_raw,
            llvm::Value *extra_ok, llvm::BasicBlock *slow_bb, llvm::BasicBlock *done_bb) {
        auto *s2 = (subop == AUTO_DEC_SUB) ? ir.CreateNot(s2_raw) : s2_raw;
        auto *nlo = ir.CreateLoad(i64, cur_num_lo);
        auto *cur_dig = ir.CreateTrunc(nlo, i32);
        auto *dig_ok = ir.CreateAnd(ir.CreateICmpSGE(cur_dig, ir.getInt32(1)),
                                    ir.CreateICmpSLE(cur_dig, ir.getInt32(18)));
        auto *e1_ok = ir.CreateAnd(ir.CreateICmpSGE(e1_32, ir.getInt32(-15000)),
                                   ir.CreateICmpSLE(e1_32, ir.getInt32(15000)));
        auto *e2_ok = ir.CreateAnd(ir.CreateICmpSGE(e2_32, ir.getInt32(-15000)),
                                   ir.CreateICmpSLE(e2_32, ir.getInt32(15000)));
        auto *swap = ir.CreateICmpSLT(e1_32, e2_32);
        auto *ea = ir.CreateSelect(swap, e2_32, e1_32);
        auto *eb = ir.CreateSelect(swap, e1_32, e2_32);
        auto *da = ir.CreateSelect(swap, d2_32, d1_32);
        auto *delta = ir.CreateSub(ea, eb);
        auto *eq_e = ir.CreateICmpEQ(e1_32, e2_32);
        auto *both_nz = ir.CreateAnd(ir.CreateICmpNE(c1, ir.getInt64(0)),
                                     ir.CreateICmpNE(c2, ir.getInt64(0)));
        auto *scale_ok = ir.CreateOr(
            eq_e, ir.CreateAnd(both_nz, ir.CreateICmpSLE(ir.CreateAdd(da, delta), ir.getInt32(18))));
        auto *clean_ok = emit_v_clean_for_fast_dec(v0);
        auto *pre_ok = ir.CreateAnd(
            ir.CreateAnd(extra_ok, dig_ok),
            ir.CreateAnd(ir.CreateAnd(e1_ok, e2_ok), ir.CreateAnd(scale_ok, clean_ok)));

        auto *calc_bb = add_bb("dadd.calc");
        auto *store_bb = add_bb("dadd.store");
        ir.CreateCondBr(pre_ok, calc_bb, slow_bb, hot_branch);

        ir.SetInsertPoint(calc_bb);
        auto *ca = ir.CreateSelect(swap, c2, c1);
        auto *cb = ir.CreateSelect(swap, c1, c2);
        auto *sa = ir.CreateSelect(swap, s2, s1);
        auto *sb = ir.CreateSelect(swap, s1, s2);
        auto *ca_sc = ir.CreateMul(ca, emit_pow10_u64(delta));
        auto *same_s = ir.CreateICmpEQ(sa, sb);
        auto *sum_c = ir.CreateAdd(ca_sc, cb);
        auto *gt_c = ir.CreateICmpUGT(ca_sc, cb);
        auto *eq_c = ir.CreateICmpEQ(ca_sc, cb);
        auto *diff_c = ir.CreateSelect(gt_c, ir.CreateSub(ca_sc, cb), ir.CreateSub(cb, ca_sc));
        auto *diff_s = ir.CreateSelect(eq_c, ir.getFalse(), ir.CreateSelect(gt_c, sa, sb));
        auto *res_c = ir.CreateSelect(same_s, sum_c, diff_c);
        auto *res_s = ir.CreateSelect(same_s, sa, diff_s);
        auto *fits = ir.CreateICmpULT(res_c, emit_pow10_u64(cur_dig));
        ir.CreateCondBr(fits, store_bb, slow_bb, hot_branch);

        ir.SetInsertPoint(store_bb);
        auto *res_d = ir.CreateTrunc(emit_count_digits_u64(res_c), i8);
        emit_store_fast_dec(v0, ir.CreateTrunc(eb, i16), res_d, res_s, res_c, false);
        ir.CreateBr(done_bb);
    }

    void emit_try_inline_mul(
            llvm::Value *v0,
            llvm::Value *c1, llvm::Value *e1_32, llvm::Value *d1_32, llvm::Value *s1,
            llvm::Value *c2, llvm::Value *e2_32, llvm::Value *d2_32, llvm::Value *s2,
            llvm::Value *extra_ok, llvm::BasicBlock *slow_bb, llvm::BasicBlock *done_bb) {
        auto *nlo = ir.CreateLoad(i64, cur_num_lo);
        auto *cur_dig = ir.CreateTrunc(nlo, i32);
        auto *dig_ok = ir.CreateAnd(ir.CreateICmpSGE(cur_dig, ir.getInt32(1)),
                                    ir.CreateICmpSLE(cur_dig, ir.getInt32(18)));
        auto *e_sum = ir.CreateAdd(e1_32, e2_32);
        auto *e_ok = ir.CreateAnd(ir.CreateICmpSGE(e_sum, ir.getInt32(-15000)),
                                  ir.CreateICmpSLE(e_sum, ir.getInt32(15000)));
        auto *d_sum = ir.CreateAdd(d1_32, d2_32);
        auto *d_ok = ir.CreateICmpSLE(d_sum, ir.getInt32(19));
        auto *clean_ok = emit_v_clean_for_fast_dec(v0);
        auto *pre_ok = ir.CreateAnd(
            ir.CreateAnd(extra_ok, dig_ok),
            ir.CreateAnd(ir.CreateAnd(e_ok, d_ok), clean_ok));

        auto *calc_bb = add_bb("dmul.calc");
        auto *store_bb = add_bb("dmul.store");
        ir.CreateCondBr(pre_ok, calc_bb, slow_bb, hot_branch);

        ir.SetInsertPoint(calc_bb);
        auto *prod = ir.CreateMul(c1, c2);
        auto *fits = ir.CreateICmpULT(prod, emit_pow10_u64(cur_dig));
        ir.CreateCondBr(fits, store_bb, slow_bb, hot_branch);

        ir.SetInsertPoint(store_bb);
        auto *res_d = ir.CreateTrunc(emit_count_digits_u64(prod), i8);
        auto *res_s = ir.CreateXor(s1, s2);
        emit_store_fast_dec(v0, ir.CreateTrunc(e_sum, i16), res_d, res_s, prod, false);
        ir.CreateBr(done_bb);
    }

    void lower() {
        const uint32_t n_slots = desc.nominal_slots;
        const uint32_t n_insts = desc.inst_count;

        uint32_t max_pc = desc.start_pc;
        std::vector<uint8_t> is_leader(n_insts + 1, 0);
        is_leader[0] = 1;
        bool proc_needs_cpool = false;
        bool proc_needs_fslots = false;
        bool proc_needs_dec = false;
        bool proc_has_links = false;
        reg_has_link.assign(n_slots, 0u);
        uint32_t native_window = n_slots;
        uint32_t fixed_native_args = 0;
        for (uint32_t r = 0; r < n_slots; ++r) {
            if (desc.fixed_slot_ptrs && desc.fixed_slot_ptrs[r] && is_used(r)) {
                proc_needs_fslots = true;
                break;
            }
        }
        for (uint32_t i = 0; i < n_insts; ++i) {
            const auto &ins = desc.insts[i];
            max_pc = std::max(max_pc, raw_pc(ins.pc));
            if (ins.op == AUTO_OP_LINKATTR1 || ins.op == AUTO_OP_MINLINKATTR1 ||
                ins.op == AUTO_OP_MINLINKATTR1_IMM || ins.op == AUTO_OP_ELIDED_LINKREF ||
                ins.op == AUTO_OP_LINK || ins.op == AUTO_OP_LINKREF) {
                if (ins.r0 < n_slots) {
                    reg_has_link[ins.r0] = 1u;
                    proc_has_links = true;
                }
            }
            if (ins.op == AUTO_OP_DEC_UNARY || ins.op == AUTO_OP_DEC_RRR ||
                ins.op == AUTO_OP_DEC_LIT || ins.op == AUTO_OP_BR_DEC_RR) {
                proc_needs_dec = true;
            }
            if (!forge_aot &&
                (ins.op == AUTO_OP_LOAD_STR || ins.op == AUTO_OP_RET_STR ||
                 (ins.op == AUTO_OP_SEQ_CONST && ins.str_len > 8) ||
                 ins.op == AUTO_OP_REQ_FAST_CONST || ins.op == AUTO_OP_BGET_CONST ||
                 ins.op == AUTO_OP_BGETF_CONST || ins.op == AUTO_OP_DEC_LIT ||
                 (ins.op == AUTO_OP_DEC_UNARY && (ins.flags & 1u) != 0u))) {
                proc_needs_cpool = true;
            }
            switch (static_cast<rxvm_auto_op>(ins.op)) {
                case AUTO_OP_CALL_NATIVE:
                    if (ins.subop == AUTO_CALL_COUNTED)
                        native_window = std::min(native_window, ins.r1 + 1u);
                    else
                        fixed_native_args = std::max(fixed_native_args, uint32_t(ins.flags));
                    break;
                case AUTO_OP_JUMP:
                case AUTO_OP_BCTP:
                case AUTO_OP_BCF:
                case AUTO_OP_UNLINKBR:
                    if (ins.target0 < n_insts) is_leader[ins.target0] = 1;
                    if (i + 1 < n_insts) is_leader[i + 1] = 1;
                    break;
                case AUTO_OP_BRF:
                case AUTO_OP_BRT:
                case AUTO_OP_BR_CMP_RR:
                case AUTO_OP_BR_CMP_RI:
                case AUTO_OP_BR_FCMP_RR:
                case AUTO_OP_BR_DEC_RR:
                case AUTO_OP_BRTPANDT:
                case AUTO_OP_BRTPT:
                    if (ins.target0 < n_insts) is_leader[ins.target0] = 1;
                    if (i + 1 < n_insts) is_leader[i + 1] = 1;
                    break;
                case AUTO_OP_BRTF:
                    if (ins.target0 < n_insts) is_leader[ins.target0] = 1;
                    if (ins.target1 < n_insts) is_leader[ins.target1] = 1;
                    if (i + 1 < n_insts) is_leader[i + 1] = 1;
                    break;
                case AUTO_OP_JUMP_TABLE:
                    if (ins.aux < desc.jump_table_count) {
                        const auto &jt = desc.jump_tables[ins.aux];
                        for (uint32_t k = 0; k < jt.count; ++k)
                            if (jt.target_insts[k] < n_insts) is_leader[jt.target_insts[k]] = 1;
                    }
                    if (i + 1 < n_insts) is_leader[i + 1] = 1;
                    break;
                case AUTO_OP_RET_VOID:
                case AUTO_OP_RET_INT:
                case AUTO_OP_RET_FLOAT:
                case AUTO_OP_RET_REG:
                case AUTO_OP_RET_STR:
                case AUTO_OP_DEOPT:
                    if (i + 1 < n_insts) is_leader[i + 1] = 1;
                    break;
                default:
                    break;
            }
        }

        if (max_pc >= desc.start_pc) {
            pc_deopt_bbs.resize((max_pc - desc.start_pc) + 1u, nullptr);
        }
        auto *entry_bb = add_bb("entry");
        inst_blocks.resize(n_insts + 1, nullptr);
        for (uint32_t i = 0; i < n_insts; ++i) {
            if (is_leader[i]) inst_blocks[i] = add_bb("L");
        }

        ir.SetInsertPoint(entry_bb);
        open = true;
        unboxed_vars.resize(n_slots, nullptr);
        unboxed_f64_vars.resize(n_slots, nullptr);
        slot_ptrs.resize(n_slots, nullptr);

        /* Allocate once on entry, never inside a guest loop. Counted calls
         * address a contiguous suffix of the live pointer slots so LINK and
         * UNLINK automatically update the window. No scalar copyback. */
        llvm::Value *fixed_argv = fixed_native_args
            ? ir.CreateAlloca(ptr, ir.getInt32(fixed_native_args), "native.args") : nullptr;
        llvm::Value *counted_argv = native_window < n_slots
            ? ir.CreateAlloca(ptr, ir.getInt32(n_slots - native_window), "native.window") : nullptr;
        for (uint32_t r = 0; r < n_slots; ++r) {
            if (r >= native_window) {
                slot_ptrs[r] = ir.CreateConstInBoundsGEP1_64(ptr, counted_argv, r - native_window);
                continue;
            }
            if (!is_used(r) || is_const_ptr(r)) continue;
            if (is_unboxed(r)) {
                unboxed_vars[r] = ir.CreateAlloca(i64, nullptr, "u");
            } else if (is_unboxed_f64(r)) {
                unboxed_f64_vars[r] = ir.CreateAlloca(f64, nullptr, "uf");
            } else {
                slot_ptrs[r] = ir.CreateAlloca(ptr, nullptr, "p");
            }
        }
        inc_cd_var = ir.CreateAlloca(ir.getInt1Ty(), nullptr, "inc.cd");
        ir.CreateStore(ir.getFalse(), inc_cd_var);
        if (desc.needs_warm_frame) {
            wf_var = ir.CreateAlloca(ptr, nullptr, "wf");
            wf_base_var = ir.CreateAlloca(ptr, nullptr, "wf.base");
            if (proc_has_links) {
                wf_locs_var = ir.CreateAlloca(ptr, nullptr, "wf.locs");
            }
            wf_depth_var = ir.CreateAlloca(i32, nullptr, "wf.depth");
            ir.CreateStore(llvm::ConstantPointerNull::get(ptr), wf_var);
        }
        cur_num_lo = ir.CreateAlloca(i64, nullptr, "num.lo");
        cur_num_hi = ir.CreateAlloca(i32, nullptr, "num.hi");
        if (desc.overrides_num_ctx) {
            ir.CreateStore(ir.getInt64(desc.init_num_lo), cur_num_lo);
            ir.CreateStore(ir.getInt32(desc.init_num_hi), cur_num_hi);
        } else {
            ir.CreateStore(ir.CreateLoad(i64, byte_gep(rt_arg, offsetof(rxvm_auto_runtime_abi, num_lo))), cur_num_lo);
            ir.CreateStore(ir.CreateLoad(i32, byte_gep(rt_arg, offsetof(rxvm_auto_runtime_abi, num_hi))), cur_num_hi);
        }
        if (proc_needs_dec) {
            auto *mc_ld = ir.CreateLoad(i8, byte_gep(rt_arg, offsetof(rxvm_auto_runtime_abi, is_builtin_mc)));
            mc_ld->setMetadata(llvm::LLVMContext::MD_invariant_load, llvm::MDNode::get(ctx, {}));
            is_mc_bool = ir.CreateICmpNE(mc_ld, ir.getInt8(0));
        }
        if (proc_needs_fslots) {
            auto *fp = ir.CreateLoad(ptr, byte_gep(rt_arg, rt_off_fixed_slots(desc.proc_id)));
            fp->setMetadata(llvm::LLVMContext::MD_invariant_load, llvm::MDNode::get(ctx, {}));
            fslots_base_val = fp;
        }
        if (proc_needs_cpool) {
            auto *cp = ir.CreateLoad(ptr, byte_gep(rt_arg, rt_off_proc_cpools(desc.proc_id)));
            cp->setMetadata(llvm::LLVMContext::MD_invariant_load, llvm::MDNode::get(ctx, {}));
            cpool_base_val = cp;
        }

        const uint32_t max_formal = std::min<uint32_t>(desc.min_args, RXVM_AUTO_MAX_ARGS);
        const uint32_t req_args = std::min<uint32_t>(desc.min_written_args, max_formal);
        auto *omitted_cell = ir.CreateLoad(ptr, byte_gep(rt_arg, rt_off_omitted_arg_cell()));
        llvm::Value *incoming_args[RXVM_AUTO_MAX_ARGS] = {};
        if (max_formal > 0) incoming_args[0] = fn->getArg(3);
        if (max_formal > 1) incoming_args[1] = fn->getArg(4);
        if (max_formal > 2) incoming_args[2] = fn->getArg(5);
        if (max_formal > 3) incoming_args[3] = fn->getArg(6);
        for (uint32_t k = 4; k < max_formal; ++k) {
            incoming_args[k] = ir.CreateLoad(ptr, byte_gep(rt_arg, rt_off_extra_arg(k)));
        }

        for (uint32_t r = 0; r < n_slots; ++r) {
            if (r >= native_window && is_const_ptr(r))
                ir.CreateStore(fixed_slot_ptr_of(r), slot_ptrs[r]);
            if (!is_used(r) || is_const_ptr(r)) continue;
            if (is_unboxed(r)) {
                ir.CreateStore(ir.getInt64(0), unboxed_vars[r]);
            } else if (is_unboxed_f64(r)) {
                ir.CreateStore(llvm::ConstantFP::get(f64, 0.0), unboxed_f64_vars[r]);
            } else if (r >= desc.arg_reg && (r - desc.arg_reg) < max_formal && incoming_args[r - desc.arg_reg]) {
                uint32_t k = r - desc.arg_reg;
                llvm::Value *arg_v = incoming_args[k];
                if (k >= req_args) {
                    auto *present = ir.CreateAnd(ir.CreateICmpULT(ir.getInt64(k), argc_arg),
                                                 ir.CreateIsNotNull(arg_v));
                    arg_v = ir.CreateSelect(present, arg_v, omitted_cell);
                }
                ir.CreateStore(arg_v, slot_ptrs[r]);
            } else if (desc.fixed_slot_ptrs && desc.fixed_slot_ptrs[r]) {
                ir.CreateStore(fixed_slot_ptr_of(r), slot_ptrs[r]);
            } else {
                ir.CreateStore(llvm::ConstantPointerNull::get(ptr), slot_ptrs[r]);
            }
        }

        auto *cd_ptr = byte_gep(rt_arg, offsetof(rxvm_auto_runtime_abi, call_depth));
        auto *cd_cur = ir.CreateLoad(i32, cd_ptr);
        auto *depth_ok = ir.CreateICmpULT(cd_cur, ir.getInt32(384));
        auto *argc_ok = ir.CreateAnd(ir.CreateICmpUGE(argc_arg, ir.getInt64(req_args)),
                                     ir.CreateICmpULE(argc_arg, ir.getInt64(RXVM_AUTO_MAX_ARGS)));
        llvm::Value *entry_ok = ir.CreateAnd(depth_ok, argc_ok);
        for (uint32_t k = 0; k < req_args && k < RXVM_AUTO_MAX_ARGS; ++k) {
            if (incoming_args[k]) {
                entry_ok = ir.CreateAnd(entry_ok, ir.CreateIsNotNull(incoming_args[k]));
            }
        }
        guard_true(entry_ok, desc.start_pc);
        emit_poll(desc.start_pc);

        /* VM-MEMO-01: Bytecode-proved pure/read-only adaptive memoization lookup */
        if (desc.memo_kind != AUTO_MEMO_NONE && desc.min_args >= 1 && desc.min_args <= 4) {
            auto *mtbl = ir.CreateLoad(ptr, byte_gep(rt_arg, rt_off_memo_tables(desc.proc_id)));
            auto *chk_bb = add_bb("memo.chk");
            auto *probe_bb = add_bb("memo.probe");
            auto *hit_bb = add_bb("memo.hit");
            auto *miss_bb = add_bb("memo.miss");
            auto *body_bb = add_bb("memo.body");

            auto *pre_bb = ir.GetInsertBlock();
            auto *memo_gate = ir.CreateAnd(ir.CreateIsNotNull(mtbl),
                                           ir.CreateICmpUGE(argc_arg, ir.getInt64(desc.min_args)));
            for (uint32_t k = 0; k < desc.min_args; ++k) {
                memo_gate = ir.CreateAnd(memo_gate, ir.CreateIsNotNull(incoming_args[k]));
            }
            ir.CreateCondBr(memo_gate, chk_bb, body_bb, hot_branch);

            ir.SetInsertPoint(chk_bb);
            auto *dis = ir.CreateLoad(i32, byte_gep(mtbl, offsetof(rxvm_auto_memo_table, disabled)));
            auto *exact_argc = ir.CreateICmpEQ(argc_arg, ir.getInt64(desc.min_args));
            auto *can_use = ir.CreateAnd(ir.CreateICmpEQ(dis, ir.getInt32(0)), exact_argc);
            ir.CreateCondBr(can_use, probe_bb, body_bb, hot_branch);

            ir.SetInsertPoint(probe_bb);
            llvm::Value *ks[4];
            for (uint32_t k = 0; k < 4u; ++k) {
                if (k >= desc.min_args || desc.param_kinds[k] == AUTO_PARAM_UNUSED || !incoming_args[k]) {
                    ks[k] = ir.getInt64(0);
                } else if (desc.param_kinds[k] == AUTO_PARAM_INT) {
                    ks[k] = emit_load_cell_int(incoming_args[k]);
                } else {
                    auto *p_int = ir.CreateZExtOrTrunc(ir.CreatePtrToInt(incoming_args[k], word), i64);
                    auto *u_word = ir.CreateLoad(i64, byte_gep(incoming_args[k], lay.int_offset));
                    ks[k] = ir.CreateXor(p_int, ir.CreateShl(u_word, 1));
                }
            }
            llvm::Value *ver = ir.getInt64(0);
            if (desc.memo_kind == AUTO_MEMO_PURE_READONLY) {
                ver = ir.CreateLoad(i64, byte_gep(rt_arg, offsetof(rxvm_auto_runtime_abi, global_epoch)));
                for (uint32_t b = 0; b < 8u; ++b) {
                    if (desc.memo_bucket_mask & (1u << b)) {
                        size_t boff = offsetof(rxvm_auto_runtime_abi, epoch_buckets) + b * sizeof(uint32_t);
                        auto *bv = ir.CreateZExt(ir.CreateLoad(i32, byte_gep(rt_arg, boff)), i64);
                        ver = ir.CreateAdd(ver, bv);
                    }
                }
            }
            auto *tag = ir.CreateOr(ir.CreateAdd(argc_arg, ir.getInt64(1)), ir.CreateShl(ver, 8));
            auto *h0 = ir.CreateMul(ks[0], ir.getInt64(UINT64_C(11400714819323198485)));
            auto *h1 = ir.CreateMul(ks[1], ir.getInt64(UINT64_C(14029467366897019727)));
            auto *h2 = ir.CreateMul(ks[2], ir.getInt64(UINT64_C(1609587929392839161)));
            auto *h3 = ir.CreateMul(ks[3], ir.getInt64(UINT64_C(9650029242287828579)));
            auto *hmix = ir.CreateXor(ir.CreateXor(h0, h1), ir.CreateXor(h2, h3));
            auto *slot_idx = ir.CreateLShr(hmix, 58); /* 0..63 */
            auto *ents_base = byte_gep(mtbl, offsetof(rxvm_auto_memo_table, entries));
            auto *ent_off = ir.CreateMul(slot_idx, ir.getInt64(sizeof(rxvm_auto_memo_entry)));
            auto *ent_ptr = ir.CreateGEP(i8, ents_base, ent_off);

            auto *pr_ptr = byte_gep(mtbl, offsetof(rxvm_auto_memo_table, probes));
            auto *ht_ptr = byte_gep(mtbl, offsetof(rxvm_auto_memo_table, hits));
            auto *pr_new = ir.CreateAdd(ir.CreateLoad(i64, pr_ptr), ir.getInt64(1));
            ir.CreateStore(pr_new, pr_ptr);

            auto *e_tag = ir.CreateLoad(i64, byte_gep(ent_ptr, offsetof(rxvm_auto_memo_entry, tag_valid)));
            auto *e_k0 = ir.CreateLoad(i64, byte_gep(ent_ptr, offsetof(rxvm_auto_memo_entry, k0)));
            auto *e_k1 = ir.CreateLoad(i64, byte_gep(ent_ptr, offsetof(rxvm_auto_memo_entry, k1)));
            auto *e_k2 = ir.CreateLoad(i64, byte_gep(ent_ptr, offsetof(rxvm_auto_memo_entry, k2)));
            auto *e_k3 = ir.CreateLoad(i64, byte_gep(ent_ptr, offsetof(rxvm_auto_memo_entry, k3)));
            auto *m_ok = ir.CreateAnd(
                ir.CreateICmpEQ(e_tag, tag),
                ir.CreateAnd(ir.CreateAnd(ir.CreateICmpEQ(e_k0, ks[0]), ir.CreateICmpEQ(e_k1, ks[1])),
                             ir.CreateAnd(ir.CreateICmpEQ(e_k2, ks[2]), ir.CreateICmpEQ(e_k3, ks[3]))));
            ir.CreateCondBr(m_ok, hit_bb, miss_bb, hot_branch);

            ir.SetInsertPoint(hit_bb);
            ir.CreateStore(ir.CreateAdd(ir.CreateLoad(i64, ht_ptr), ir.getInt64(1)), ht_ptr);
            auto *cval = ir.CreateLoad(i64, byte_gep(ent_ptr, offsetof(rxvm_auto_memo_entry, val)));
            auto *hit_rc = add_bb("memo.hit.rc");
            auto *hit_ret = add_bb("memo.hit.ret");
            ir.CreateCondBr(ir.CreateIsNotNull(ret_cell_arg), hit_rc, hit_ret);
            ir.SetInsertPoint(hit_rc);
            auto *st_ty = llvm::FunctionType::get(ir.getVoidTy(), {ptr, i64}, false);
            ir.CreateCall(ext_cb("rxvm_auto_cb_store_scalar_return", st_ty), {ret_cell_arg, cval});
            ir.CreateBr(hit_ret);
            ir.SetInsertPoint(hit_ret);
            emit_return_pair(ir.getInt64(RXVM_AUTO_OK), cval);

            /* Miss: check adaptive profitability gate at probe 256 (< 32 hits -> disable!) */
            ir.SetInsertPoint(miss_bb);
            auto *at_window = ir.CreateICmpEQ(pr_new, ir.getInt64(256));
            auto *cur_hits = ir.CreateLoad(i64, ht_ptr);
            auto *low_hits = ir.CreateICmpULT(cur_hits, ir.getInt64(32));
            auto *should_dis = ir.CreateAnd(at_window, low_hits);
            auto *dis_bb = add_bb("memo.dis");
            auto *miss_done = add_bb("memo.miss.done");
            ir.CreateCondBr(should_dis, dis_bb, miss_done, cold_branch);
            ir.SetInsertPoint(dis_bb);
            ir.CreateStore(ir.getInt32(1), byte_gep(mtbl, offsetof(rxvm_auto_memo_table, disabled)));
            ir.CreateBr(miss_done);
            ir.SetInsertPoint(miss_done);
            ir.CreateBr(body_bb);

            ir.SetInsertPoint(body_bb);
            open = true;
            auto *nullp = llvm::ConstantPointerNull::get(ptr);
            auto *s_phi = ir.CreatePHI(ptr, 3, "memo.s");
            s_phi->addIncoming(nullp, pre_bb);
            s_phi->addIncoming(nullp, chk_bb);
            s_phi->addIncoming(ent_ptr, miss_done);
            auto *t_phi = ir.CreatePHI(i64, 3, "memo.t");
            t_phi->addIncoming(ir.getInt64(0), pre_bb);
            t_phi->addIncoming(ir.getInt64(0), chk_bb);
            t_phi->addIncoming(tag, miss_done);
            memo_slot_ptr = s_phi;
            memo_tag_val = t_phi;
            for (uint32_t k = 0; k < 4u; ++k) {
                auto *kp = ir.CreatePHI(i64, 3);
                kp->addIncoming(ir.getInt64(0), pre_bb);
                kp->addIncoming(ir.getInt64(0), chk_bb);
                kp->addIncoming(ks[k], miss_done);
                memo_k_vals[k] = kp;
            }
        }

        /* Acquire warm frame if needed */
        if (desc.needs_warm_frame) {
            auto *pd_ptr = byte_gep(rt_arg, offsetof(rxvm_auto_runtime_abi, proc_depth) +
                                            static_cast<size_t>(desc.proc_id) * sizeof(uint32_t));
            auto *d = ir.CreateLoad(i32, pd_ptr);
            guard_true(ir.CreateICmpULT(d, ir.getInt32(RXVM_AUTO_MAX_DEPTH)), desc.start_pc);
            ir.CreateStore(d, wf_depth_var);

            auto *wf_row = ir.CreateLoad(ptr, byte_gep(rt_arg, rt_off_warm_frames(desc.proc_id)));
            auto *wf_slot = ir.CreateGEP(ptr, wf_row, ir.CreateZExt(d, word));
            auto *cached_wf = ir.CreateLoad(ptr, wf_slot);
            auto *have_wf = add_bb("wf.have");
            auto *alloc_wf = add_bb("wf.alloc");
            auto *ready_wf = add_bb("wf.ready");
            ir.CreateCondBr(ir.CreateIsNotNull(cached_wf), have_wf, alloc_wf, hot_branch);

            ir.SetInsertPoint(alloc_wf);
            auto *acq_ty = llvm::FunctionType::get(ptr, {ptr, i32, i32}, false);
            auto *fresh_wf = ir.CreateCall(ext_cb("rxvm_auto_cb_acquire_warm_frame", acq_ty),
                {rt_arg, ir.getInt32(desc.proc_id), d});
            uint32_t alloc_failure = desc.has_guard_tokens
                ? RXVM_AUTO_FAULT_PC(RXSIGNAL_FAILURE, desc.start_pc) : desc.start_pc;
            guard_true(ir.CreateIsNotNull(fresh_wf), alloc_failure);
            auto *alloc_done = ir.GetInsertBlock();
            ir.CreateBr(ready_wf);

            ir.SetInsertPoint(have_wf);
            ir.CreateBr(ready_wf);

            ir.SetInsertPoint(ready_wf);
            auto *wf_phi = ir.CreatePHI(ptr, 2, "wf.val");
            wf_phi->addIncoming(cached_wf, have_wf);
            wf_phi->addIncoming(fresh_wf, alloc_done);
            ir.CreateStore(wf_phi, wf_var);
            ir.CreateStore(ir.CreateAdd(d, ir.getInt32(1)), pd_ptr);

            auto *wb = ir.CreateLoad(ptr, byte_gep(wf_phi, lay.frame_baselocals_offset));
            ir.CreateStore(wb, wf_base_var);
            if (wf_locs_var) {
                auto *wl = ir.CreateLoad(ptr, byte_gep(wf_phi, lay.frame_locals_offset));
                ir.CreateStore(wl, wf_locs_var);
                for (uint32_t r = 0; r < reg_has_link.size(); ++r) {
                    if (reg_has_link[r]) clear_wf_link_ptr(r);
                }
            }
            for (uint32_t r = 0; r < desc.owned_locals; ++r) {
                if (is_used(r) && !is_any_unboxed(r) && slot_ptrs[r]) {
                    auto *bc = ir.CreateLoad(ptr, ir.CreateConstInBoundsGEP1_64(ptr, wb, r));
                    ir.CreateStore(bc, slot_ptrs[r]);
                }
            }
            const uint32_t a0 = desc.arg_reg - 1;
            if (is_used(a0) && slot_ptrs[a0]) {
                auto *bc_a0 = ir.CreateLoad(ptr, ir.CreateConstInBoundsGEP1_64(ptr, wb, a0));
                emit_store_cell_int(bc_a0, argc_arg, true);
                ir.CreateStore(bc_a0, slot_ptrs[a0]);
            }
        }

        auto *cd_after = ir.CreateLoad(i32, cd_ptr);
        ir.CreateStore(ir.CreateAdd(cd_after, ir.getInt32(1)), cd_ptr);
        ir.CreateStore(ir.getTrue(), inc_cd_var);

        if (n_insts == 0) {
            emit_leave_frame();
            emit_return_pair(ir.getInt64(RXVM_AUTO_OK), ir.getInt64(0));
        } else {
            ir.CreateBr(inst_blocks[0]);
            ir.ClearInsertionPoint();
            open = false;
        }

        llvm::Value *elided_ref_target = nullptr;

        for (uint32_t i = 0; i < n_insts; ++i) {
            if (inst_blocks[i]) {
                if (open) ir.CreateBr(inst_blocks[i]);
                ir.SetInsertPoint(inst_blocks[i]);
                open = true;
                elided_ref_target = nullptr;
                clear_cached_obj();
            } else if (!open) {
                continue;
            }

            const auto &ins = desc.insts[i];
            const auto op = static_cast<rxvm_auto_op>(ins.op);
            bool preserves_cached_obj = false;
            switch (op) {
                case AUTO_OP_NOP:
                case AUTO_OP_ASSERT_INIT:
                case AUTO_OP_ISETATTR1:
                case AUTO_OP_FSETATTR1:
                case AUTO_OP_LINKATTR1:
                case AUTO_OP_ELIDED_LINKREF:
                case AUTO_OP_LINK:
                case AUTO_OP_LINKREF:
                case AUTO_OP_UNLINK:
                case AUTO_OP_UNLINK2:
                    preserves_cached_obj = true;
                    break;
                case AUTO_OP_IS_INIT:
                case AUTO_OP_IGETATTR1:
                case AUTO_OP_FGETATTR1:
                case AUTO_OP_IGETUNLINK:
                case AUTO_OP_LOAD_INT:
                case AUTO_OP_ICOPY:
                case AUTO_OP_BTOI:
                case AUTO_OP_NOT:
                case AUTO_OP_INC_IMM:
                case AUTO_OP_ALU_RRR:
                case AUTO_OP_ALU_RRI:
                case AUTO_OP_ALU_RIR:
                case AUTO_OP_CMP_RRR:
                case AUTO_OP_CMP_RRI:
                case AUTO_OP_CMP_RIR:
                case AUTO_OP_ICHKRNG:
                case AUTO_OP_LOAD_FLOAT:
                case AUTO_OP_NULL_FLOAT:
                case AUTO_OP_FCOPY:
                case AUTO_OP_ITOF:
                case AUTO_OP_FTOI:
                case AUTO_OP_FALU_RRR:
                case AUTO_OP_FALU_RRF:
                case AUTO_OP_FALU_FRR:
                case AUTO_OP_FCMP_RRR:
                case AUTO_OP_FCMP_RRF:
                case AUTO_OP_FCMP_FRR:
                    preserves_cached_obj = is_any_unboxed(ins.r0);
                    break;
                default:
                    break;
            }
            if (!preserves_cached_obj) clear_cached_obj();

            auto jump_to = [&](uint32_t target_idx, uint32_t target_pc) {
                if (target_idx <= i) emit_poll(target_pc);
                ir.CreateBr(inst_blocks[target_idx]);
                ir.ClearInsertionPoint();
                open = false;
            };
            auto cond_jump = [&](llvm::Value *cond, uint32_t t_true, uint32_t pc_true,
                                 uint32_t t_false, uint32_t pc_false) {
                if (t_false >= n_insts && !inst_blocks[n_insts]) {
                    auto *fall_end = add_bb("fall.end");
                    auto *saved = ir.GetInsertBlock();
                    ir.SetInsertPoint(fall_end);
                    emit_leave_frame();
                    emit_return_pair(ir.getInt64(RXVM_AUTO_OK), ir.getInt64(0));
                    inst_blocks[n_insts] = fall_end;
                    ir.SetInsertPoint(saved);
                    open = true;
                }
                llvm::BasicBlock *bt = inst_blocks[t_true];
                llvm::BasicBlock *bf = inst_blocks[t_false];
                if (t_true <= i) {
                    auto *latch = add_bb("backedge.t");
                    auto *cur = ir.GetInsertBlock();
                    ir.SetInsertPoint(latch);
                    emit_poll(pc_true);
                    ir.CreateBr(bt);
                    bt = latch;
                    ir.SetInsertPoint(cur);
                    open = true;
                }
                if (t_false <= i) {
                    auto *latch = add_bb("backedge.f");
                    auto *cur = ir.GetInsertBlock();
                    ir.SetInsertPoint(latch);
                    emit_poll(pc_false);
                    ir.CreateBr(bf);
                    bf = latch;
                    ir.SetInsertPoint(cur);
                    open = true;
                }
                ir.CreateCondBr(cond, bt, bf);
                ir.ClearInsertionPoint();
                open = false;
            };

            switch (op) {
                case AUTO_OP_NOP:
                    break;
                case AUTO_OP_DEOPT:
                    branch_deopt(ins.pc);
                    break;
                case AUTO_OP_NUMSCI:
                case AUTO_OP_NUMENG: {
                    uint64_t lo = static_cast<uint64_t>(ins.r0);
                    uint32_t form = (op == AUTO_OP_NUMENG) ? 2u : 1u;
                    uint32_t hi = (form & 0xffu) | ((ins.r1 & 0xffu) << 8) | ((ins.r2 & 0xffu) << 16);
                    ir.CreateStore(ir.getInt64(lo), cur_num_lo);
                    ir.CreateStore(ir.getInt32(hi), cur_num_hi);
                    break;
                }
                case AUTO_OP_SETNUM: {
                    llvm::Value *val = (ins.flags & 1u)
                        ? static_cast<llvm::Value *>(ir.getInt64(ins.imm))
                        : read_int(ins.r0, ins.pc);
                    if (ins.subop == 0u) {
                        guard_true(ir.CreateAnd(ir.CreateICmpSGE(val, ir.getInt64(1)),
                                                ir.CreateICmpSLE(val, ir.getInt64(INT32_MAX))), ins.pc);
                        auto *old_lo = ir.CreateLoad(i64, cur_num_lo);
                        auto *keep_fuz = ir.CreateAnd(old_lo, ir.getInt64(UINT64_C(0xffffffff00000000)));
                        ir.CreateStore(ir.CreateOr(keep_fuz, ir.CreateAnd(val, ir.getInt64(UINT64_C(0xffffffff)))), cur_num_lo);
                    } else if (ins.subop == 1u) {
                        guard_true(ir.CreateAnd(ir.CreateICmpSGE(val, ir.getInt64(0)),
                                                ir.CreateICmpSLE(val, ir.getInt64(INT32_MAX))), ins.pc);
                        auto *old_lo = ir.CreateLoad(i64, cur_num_lo);
                        auto *keep_dig = ir.CreateAnd(old_lo, ir.getInt64(UINT64_C(0xffffffff)));
                        ir.CreateStore(ir.CreateOr(keep_dig, ir.CreateShl(val, 32)), cur_num_lo);
                    } else {
                        guard_true(ir.CreateOr(ir.CreateICmpEQ(val, ir.getInt64(1)),
                                               ir.CreateICmpEQ(val, ir.getInt64(2))), ins.pc);
                        uint32_t shift = (ins.subop == 2u) ? 0u : (ins.subop == 3u) ? 8u : 16u;
                        uint32_t mask = ~(0xffu << shift);
                        auto *old_hi = ir.CreateLoad(i32, cur_num_hi);
                        auto *v32 = ir.CreateTrunc(val, i32);
                        if (shift) v32 = ir.CreateShl(v32, shift);
                        ir.CreateStore(ir.CreateOr(ir.CreateAnd(old_hi, ir.getInt32(mask)), v32), cur_num_hi);
                    }
                    break;
                }
                case AUTO_OP_GETNUM: {
                    llvm::Value *res = nullptr;
                    if (ins.subop == 0u) {
                        auto *lo = ir.CreateLoad(i64, cur_num_lo);
                        res = ir.CreateSExt(ir.CreateTrunc(lo, i32), i64);
                    } else if (ins.subop == 1u) {
                        auto *lo = ir.CreateLoad(i64, cur_num_lo);
                        res = ir.CreateSExt(ir.CreateTrunc(ir.CreateLShr(lo, 32), i32), i64);
                    } else {
                        uint32_t shift = (ins.subop == 2u) ? 0u : (ins.subop == 3u) ? 8u : 16u;
                        auto *hi = ir.CreateLoad(i32, cur_num_hi);
                        auto *fld = shift ? ir.CreateLShr(hi, shift) : hi;
                        res = ir.CreateZExt(ir.CreateAnd(fld, ir.getInt32(0xffu)), i64);
                    }
                    write_int_raw(ins.r0, res, ins.pc, false);
                    break;
                }
                case AUTO_OP_JUMP:
                    jump_to(ins.target0, desc.insts[ins.target0].pc);
                    break;
                case AUTO_OP_UNLINKBR:
                    reset_slot_ptr(ins.r0);
                    jump_to(ins.target0, desc.insts[ins.target0].pc);
                    break;
                case AUTO_OP_BCTP: {
                    auto *v = read_int(ins.r0, ins.pc);
                    auto *ov = ir.CreateBinaryIntrinsic(llvm::Intrinsic::sadd_with_overflow, v, ir.getInt64(1));
                    commit_integer_result(ir.CreateNot(ir.CreateExtractValue(ov, 1)), ins.pc, [&] {
                        write_int_raw(ins.r0, ir.CreateExtractValue(ov, 0), ins.pc, false);
                    });
                    jump_to(ins.target0, desc.insts[ins.target0].pc);
                    break;
                }
                case AUTO_OP_BCF: {
                    auto *v0 = read_int(ins.r0, ins.pc);
                    auto *is_z = ir.CreateICmpEQ(v0, ir.getInt64(0));
                    auto *cur = ir.GetInsertBlock();
                    auto *step_bb = add_bb("bcf.step");
                    llvm::BasicBlock *bt = inst_blocks[ins.target0];
                    if (ins.target0 <= i) {
                        auto *latch = add_bb("latch.bcf");
                        ir.SetInsertPoint(latch);
                        emit_poll(desc.insts[ins.target0].pc);
                        ir.CreateBr(bt);
                        bt = latch;
                    }
                    ir.SetInsertPoint(cur);
                    ir.CreateCondBr(is_z, bt, step_bb);
                    ir.SetInsertPoint(step_bb);
                    open = true;
                    auto *ov0 = ir.CreateBinaryIntrinsic(llvm::Intrinsic::ssub_with_overflow, v0, ir.getInt64(1));
                    llvm::Value *ok = ir.CreateNot(ir.CreateExtractValue(ov0, 1));
                    llvm::Value *nv1 = nullptr;
                    if (ins.r1 != UINT32_MAX) {
                        auto *v1 = read_int(ins.r1, ins.pc);
                        auto *ov1 = ir.CreateBinaryIntrinsic(llvm::Intrinsic::sadd_with_overflow, v1, ir.getInt64(1));
                        ok = ir.CreateAnd(ok, ir.CreateNot(ir.CreateExtractValue(ov1, 1)));
                        nv1 = ir.CreateExtractValue(ov1, 0);
                    }
                    commit_integer_result(ok, ins.pc, [&] {
                        write_int_raw(ins.r0, ir.CreateExtractValue(ov0, 0), ins.pc, false);
                        if (ins.r1 != UINT32_MAX) write_int_raw(ins.r1, nv1, ins.pc, false);
                    });
                    if (i + 1 < n_insts) {
                        jump_to(i + 1, desc.insts[i + 1].pc);
                    }
                    break;
                }
                case AUTO_OP_BRF: {
                    auto *c = ir.CreateICmpEQ(read_int(ins.r0, ins.pc), ir.getInt64(0));
                    cond_jump(c, ins.target0, desc.insts[ins.target0].pc,
                              i + 1, i + 1 < n_insts ? desc.insts[i + 1].pc : ins.pc);
                    break;
                }
                case AUTO_OP_BRT: {
                    auto *c = ir.CreateICmpNE(read_int(ins.r0, ins.pc), ir.getInt64(0));
                    cond_jump(c, ins.target0, desc.insts[ins.target0].pc,
                              i + 1, i + 1 < n_insts ? desc.insts[i + 1].pc : ins.pc);
                    break;
                }
                case AUTO_OP_BRTF: {
                    auto *c = ir.CreateICmpNE(read_int(ins.r0, ins.pc), ir.getInt64(0));
                    cond_jump(c, ins.target0, desc.insts[ins.target0].pc,
                              ins.target1, desc.insts[ins.target1].pc);
                    break;
                }
                case AUTO_OP_BR_CMP_RR: {
                    auto *c = eval_cmp(ins.subop, read_int(ins.r0, ins.pc), read_int(ins.r1, ins.pc));
                    cond_jump(c, ins.target0, desc.insts[ins.target0].pc,
                              i + 1, i + 1 < n_insts ? desc.insts[i + 1].pc : ins.pc);
                    break;
                }
                case AUTO_OP_BR_CMP_RI: {
                    auto *c = eval_cmp(ins.subop, read_int(ins.r0, ins.pc), ir.getInt64(ins.imm));
                    cond_jump(c, ins.target0, desc.insts[ins.target0].pc,
                              i + 1, i + 1 < n_insts ? desc.insts[i + 1].pc : ins.pc);
                    break;
                }
                case AUTO_OP_BR_FCMP_RR: {
                    auto *c = eval_fcmp(ins.subop, read_float(ins.r0, ins.pc), read_float(ins.r1, ins.pc));
                    cond_jump(c, ins.target0, desc.insts[ins.target0].pc,
                              i + 1, i + 1 < n_insts ? desc.insts[i + 1].pc : ins.pc);
                    break;
                }
                case AUTO_OP_BR_DEC_RR: {
                    auto *v1 = read_ptr(ins.r0, ins.pc, true);
                    auto *v2 = read_ptr(ins.r1, ins.pc, true);
                    if (ins.subop != AUTO_DEC_NONE) {
                        llvm::Value *mc_ok = is_mc_bool ? is_mc_bool : ir.getFalse();
                        auto *fast_bb = add_bb("dbr.fast");
                        auto *slow_bb = add_bb("dbr.slow");
                        auto *join_bb = add_bb("dbr.join");
                        llvm::Value *fl1 = nullptr, *fl2 = nullptr;
                        auto *f1_ok = emit_is_fast_dec(v1, fl1);
                        auto *f2_ok = emit_is_fast_dec(v2, fl2);
                        auto *nlo = ir.CreateLoad(i64, cur_num_lo);
                        auto *fuzz_z = ir.CreateICmpEQ(
                            ir.CreateTrunc(ir.CreateLShr(nlo, 32), i32), ir.getInt32(0));
                        auto *both_fast = ir.CreateAnd(f1_ok, f2_ok);
                        ir.CreateCondBr(ir.CreateAnd(mc_ok, ir.CreateAnd(fuzz_z, both_fast)),
                                        fast_bb, slow_bb, hot_branch);

                        ir.SetInsertPoint(fast_bb);
                        llvm::Value *c1, *e1, *d1, *neg1, *c2, *e2, *d2, *neg2;
                        emit_load_fast_dec(v1, fl1, c1, e1, d1, neg1);
                        emit_load_fast_dec(v2, fl2, c2, e2, d2, neg2);
                        auto *c_fast = emit_fast_dec_cmp_operands(
                            ins.subop, c1, e1, d1, neg1, c2, e2, d2, neg2);
                        auto *fast_end = ir.GetInsertBlock();
                        ir.CreateBr(join_bb);

                        ir.SetInsertPoint(slow_bb);
                        flush_num_ctx();
                        uint32_t packed = ins.aux | (4u << 24);
                        auto *dr_ty = llvm::FunctionType::get(i32, {ptr, i32, i32, i32, ptr, ptr, ptr}, false);
                        auto *rc = ir.CreateCall(ext_cb("rxvm_auto_cb_dec_rrr", dr_ty),
                            {rt_arg, ir.getInt32(desc.proc_id), ir.getInt32(ins.pc), ir.getInt32(packed),
                             llvm::ConstantPointerNull::get(ptr), v1, v2});
                        guard_true(ir.CreateICmpSGE(rc, ir.getInt32(0)), ins.pc);
                        auto *c_slow = ir.CreateICmpNE(rc, ir.getInt32(0));
                        auto *slow_end = ir.GetInsertBlock();
                        ir.CreateBr(join_bb);

                        ir.SetInsertPoint(join_bb);
                        open = true;
                        auto *c_phi = ir.CreatePHI(ir.getInt1Ty(), 2);
                        c_phi->addIncoming(c_fast, fast_end);
                        c_phi->addIncoming(c_slow, slow_end);
                        cond_jump(c_phi, ins.target0, desc.insts[ins.target0].pc,
                                  i + 1, i + 1 < n_insts ? desc.insts[i + 1].pc : ins.pc);
                        break;
                    }
                    flush_num_ctx();
                    uint32_t packed = ins.aux | (4u << 24);
                    auto *dr_ty = llvm::FunctionType::get(i32, {ptr, i32, i32, i32, ptr, ptr, ptr}, false);
                    auto *rc = ir.CreateCall(ext_cb("rxvm_auto_cb_dec_rrr", dr_ty),
                        {rt_arg, ir.getInt32(desc.proc_id), ir.getInt32(ins.pc), ir.getInt32(packed),
                         llvm::ConstantPointerNull::get(ptr), v1, v2});
                    guard_true(ir.CreateICmpSGE(rc, ir.getInt32(0)), ins.pc);
                    auto *c = ir.CreateICmpNE(rc, ir.getInt32(0));
                    cond_jump(c, ins.target0, desc.insts[ins.target0].pc,
                              i + 1, i + 1 < n_insts ? desc.insts[i + 1].pc : ins.pc);
                    break;
                }
                case AUTO_OP_BRTPANDT: {
                    auto *cell = read_ptr(ins.r0, ins.pc, true);
                    auto *st = ir.CreateLoad(i32, byte_gep(cell, lay.status_offset));
                    uint32_t m = static_cast<uint32_t>(ins.imm) & lay.flag_readable_mask;
                    auto *c = ir.CreateICmpNE(ir.CreateAnd(st, ir.getInt32(m)), ir.getInt32(0));
                    cond_jump(c, ins.target0, desc.insts[ins.target0].pc,
                              i + 1, i + 1 < n_insts ? desc.insts[i + 1].pc : ins.pc);
                    break;
                }
                case AUTO_OP_BRTPT: {
                    auto *cell = read_ptr(ins.r0, ins.pc, true);
                    auto *st = ir.CreateLoad(i32, byte_gep(cell, lay.status_offset));
                    auto *c = ir.CreateICmpNE(ir.CreateAnd(st, ir.getInt32(lay.flag_public_mask)), ir.getInt32(0));
                    cond_jump(c, ins.target0, desc.insts[ins.target0].pc,
                              i + 1, i + 1 < n_insts ? desc.insts[i + 1].pc : ins.pc);
                    break;
                }
                case AUTO_OP_JUMP_TABLE: {
                    const auto &jt = desc.jump_tables[ins.aux];
                    if (jt.is_int_switch) {
                        auto *key_v = read_int(ins.r0, ins.pc);
                        llvm::BasicBlock *def_dest = inst_blocks[jt.default_inst];
                        if (jt.default_inst <= i) {
                            auto *lt = add_bb("jt.def.back");
                            auto *cur = ir.GetInsertBlock();
                            ir.SetInsertPoint(lt);
                            emit_poll(jt.default_pc);
                            ir.CreateBr(def_dest);
                            def_dest = lt;
                            ir.SetInsertPoint(cur);
                        }
                        auto *sw = ir.CreateSwitch(key_v, def_dest, jt.case_count);
                        for (uint32_t k = 0; k < jt.case_count; ++k) {
                            uint32_t tidx = jt.case_target_insts[k];
                            uint32_t tpc = jt.case_target_pcs[k];
                            llvm::BasicBlock *dest = inst_blocks[tidx];
                            if (tidx <= i) {
                                auto *lt = add_bb("jt.back");
                                auto *cur = ir.GetInsertBlock();
                                ir.SetInsertPoint(lt);
                                emit_poll(tpc);
                                ir.CreateBr(dest);
                                dest = lt;
                                ir.SetInsertPoint(cur);
                            }
                            sw->addCase(ir.getInt64(jt.case_keys[k]), dest);
                        }
                        ir.ClearInsertionPoint();
                        open = false;
                        break;
                    }
                    auto *v0 = is_unboxed(ins.r0) ? llvm::ConstantPointerNull::get(ptr) : read_ptr(ins.r0, ins.pc, true);
                    llvm::Value *iv = is_unboxed(ins.r0) ? read_int(ins.r0, ins.pc) : ir.getInt64(0);
                    auto *hlp_ty = llvm::FunctionType::get(i32, {ptr, i32, i32, i32, ptr, ptr, ptr, ptr, i64}, false);
                    auto *nullp = llvm::ConstantPointerNull::get(ptr);
                    auto *res_pc = ir.CreateCall(ext_cb("rxvm_auto_cb_exec_helper", hlp_ty),
                        {rt_arg, ir.getInt32(desc.proc_id), ir.getInt32(ins.pc), ir.getInt32(ins.r1),
                         v0, nullp, nullp, nullp, iv});
                    auto *deopt_sw = deopt_bb_for_pc(ins.pc);
                    auto *sw = ir.CreateSwitch(res_pc, deopt_sw, jt.count);
                    for (uint32_t k = 0; k < jt.count; ++k) {
                        uint32_t tidx = jt.target_insts[k];
                        uint32_t tpc = jt.target_pcs[k];
                        llvm::BasicBlock *dest = inst_blocks[tidx];
                        if (tidx <= i) {
                            auto *lt = add_bb("jt.back");
                            auto *cur = ir.GetInsertBlock();
                            ir.SetInsertPoint(lt);
                            emit_poll(tpc);
                            ir.CreateBr(dest);
                            dest = lt;
                            ir.SetInsertPoint(cur);
                        }
                        sw->addCase(ir.getInt32(tpc), dest);
                    }
                    ir.ClearInsertionPoint();
                    open = false;
                    break;
                }
                case AUTO_OP_RET_VOID: {
                    emit_leave_frame();
                    emit_return_pair(ir.getInt64(RXVM_AUTO_OK), ir.getInt64(0));
                    break;
                }
                case AUTO_OP_RET_INT: {
                    auto *val = ir.getInt64(ins.imm);
                    emit_memo_store(val);
                    auto *has_rc = add_bb("ret.store");
                    auto *done_rc = add_bb("ret.done");
                    ir.CreateCondBr(ir.CreateIsNotNull(ret_cell_arg), has_rc, done_rc);
                    ir.SetInsertPoint(has_rc);
                    emit_store_cell_int(ret_cell_arg, val, true);
                    ir.CreateBr(done_rc);
                    ir.SetInsertPoint(done_rc);
                    emit_leave_frame();
                    emit_return_pair(ir.getInt64(RXVM_AUTO_OK), val);
                    break;
                }
                case AUTO_OP_RET_FLOAT: {
                    auto *dval = const_f64_bits(ins.imm);
                    ir.CreateStore(dval, byte_gep(rt_arg, offsetof(rxvm_auto_runtime_abi, ret_float_out)));
                    auto *has_rc = add_bb("ret.f.store");
                    auto *done_rc = add_bb("ret.f.done");
                    ir.CreateCondBr(ir.CreateIsNotNull(ret_cell_arg), has_rc, done_rc);
                    ir.SetInsertPoint(has_rc);
                    auto *sf_ty = llvm::FunctionType::get(ir.getVoidTy(), {ptr, f64}, false);
                    ir.CreateCall(ext_cb("rxvm_auto_cb_store_float_return", sf_ty),
                                  {ret_cell_arg, dval});
                    ir.CreateBr(done_rc);
                    ir.SetInsertPoint(done_rc);
                    emit_leave_frame();
                    emit_return_pair(ir.getInt64(RXVM_AUTO_OK), ir.getInt64(0));
                    break;
                }
                case AUTO_OP_RET_REG: {
                    if (is_unboxed(ins.r0)) {
                        auto *val = (ins.r0 < unboxed_vars.size() && unboxed_vars[ins.r0])
                            ? static_cast<llvm::Value *>(ir.CreateLoad(i64, unboxed_vars[ins.r0]))
                            : static_cast<llvm::Value *>(ir.getInt64(0));
                        emit_memo_store(val);
                        auto *has_rc = add_bb("ret.u.store");
                        auto *done_rc = add_bb("ret.u.done");
                        ir.CreateCondBr(ir.CreateIsNotNull(ret_cell_arg), has_rc, done_rc);
                        ir.SetInsertPoint(has_rc);
                        auto *st_ty = llvm::FunctionType::get(ir.getVoidTy(), {ptr, i64}, false);
                        ir.CreateCall(ext_cb("rxvm_auto_cb_store_scalar_return", st_ty),
                                      {ret_cell_arg, val});
                        ir.CreateBr(done_rc);
                        ir.SetInsertPoint(done_rc);
                        emit_leave_frame();
                        emit_return_pair(ir.getInt64(RXVM_AUTO_OK), val);
                    } else if (is_unboxed_f64(ins.r0)) {
                        auto *dval = (ins.r0 < unboxed_f64_vars.size() && unboxed_f64_vars[ins.r0])
                            ? static_cast<llvm::Value *>(ir.CreateLoad(f64, unboxed_f64_vars[ins.r0]))
                            : static_cast<llvm::Value *>(llvm::ConstantFP::get(f64, 0.0));
                        ir.CreateStore(dval, byte_gep(rt_arg, offsetof(rxvm_auto_runtime_abi, ret_float_out)));
                        auto *has_rc = add_bb("ret.uf.store");
                        auto *done_rc = add_bb("ret.uf.done");
                        ir.CreateCondBr(ir.CreateIsNotNull(ret_cell_arg), has_rc, done_rc);
                        ir.SetInsertPoint(has_rc);
                        auto *sf_ty = llvm::FunctionType::get(ir.getVoidTy(), {ptr, f64}, false);
                        ir.CreateCall(ext_cb("rxvm_auto_cb_store_float_return", sf_ty),
                                      {ret_cell_arg, dval});
                        ir.CreateBr(done_rc);
                        ir.SetInsertPoint(done_rc);
                        emit_leave_frame();
                        emit_return_pair(ir.getInt64(RXVM_AUTO_OK), ir.getInt64(0));
                    } else {
                        auto *src = read_ptr(ins.r0, ins.pc, true);
                        auto *val = emit_load_cell_int(src);
                        auto *fval = emit_load_cell_float(src);
                        ir.CreateStore(fval, byte_gep(rt_arg, offsetof(rxvm_auto_runtime_abi, ret_float_out)));
                        emit_memo_store(val);
                        auto *has_rc = add_bb("ret.b.store");
                        auto *done_rc = add_bb("ret.b.done");
                        ir.CreateCondBr(ir.CreateIsNotNull(ret_cell_arg), has_rc, done_rc);
                        ir.SetInsertPoint(has_rc);
                        llvm::Value *wf_v = desc.needs_warm_frame
                            ? static_cast<llvm::Value *>(ir.CreateLoad(ptr, wf_var))
                            : static_cast<llvm::Value *>(llvm::ConstantPointerNull::get(ptr));
                        if (is_unlinked_owned_local(ins.r0)) {
                            wf_v = ir.CreateIntToPtr(
                                ir.CreateOr(ir.CreatePtrToInt(wf_v, i64), ir.getInt64(1)), ptr);
                        }
                        auto *sb_ty = llvm::FunctionType::get(ir.getVoidTy(), {ptr, ptr, ptr, ptr}, false);
                        ir.CreateCall(ext_cb("rxvm_auto_cb_store_boxed_return", sb_ty),
                                      {rt_arg, ret_cell_arg, src, wf_v});
                        ir.CreateBr(done_rc);
                        ir.SetInsertPoint(done_rc);
                        emit_leave_frame();
                        emit_return_pair(ir.getInt64(RXVM_AUTO_OK), val);
                    }
                    break;
                }
                case AUTO_OP_RET_STR: {
                    auto *has_rc = add_bb("ret.s.store");
                    auto *done_rc = add_bb("ret.s.done");
                    ir.CreateCondBr(ir.CreateIsNotNull(ret_cell_arg), has_rc, done_rc);
                    ir.SetInsertPoint(has_rc);
                    if (forge_aot) {
                        auto *lr_ty = llvm::FunctionType::get(
                            ir.getVoidTy(), {ptr, ptr, ptr, i32, i32}, false);
                        ir.CreateCall(
                            ext_cb("rxvm_auto_cb_load_rodata_str", lr_ty),
                            {rt_arg, ret_cell_arg, rodata_lit_ptr(ins.str_ptr, ins.str_len),
                             ir.getInt32(ins.str_len), ir.getInt32(ins.aux)});
                    } else {
                        auto *ls_ty = llvm::FunctionType::get(ir.getVoidTy(), {ptr, ptr, ptr}, false);
                        ir.CreateCall(ext_cb("rxvm_auto_cb_load_const_str", ls_ty),
                                      {rt_arg, ret_cell_arg, cpool_ptr_at(ins.cpool_off)});
                    }
                    ir.CreateBr(done_rc);
                    ir.SetInsertPoint(done_rc);
                    emit_leave_frame();
                    emit_return_pair(ir.getInt64(RXVM_AUTO_OK), ir.getInt64(0));
                    break;
                }
                case AUTO_OP_LOAD_INT:
                    write_int_raw(ins.r0, ir.getInt64(ins.imm), ins.pc, true, true);
                    break;
                case AUTO_OP_LOAD_FLOAT:
                    write_float_raw(ins.r0, const_f64_bits(ins.imm), ins.pc, true);
                    break;
                case AUTO_OP_NULL_INT:
                    if (ins.r0 < unboxed_vars.size() && unboxed_vars[ins.r0])
                        ir.CreateStore(ir.getInt64(0), unboxed_vars[ins.r0]);
                    break;
                case AUTO_OP_NULL_FLOAT:
                    if (ins.r0 < unboxed_f64_vars.size() && unboxed_f64_vars[ins.r0])
                        ir.CreateStore(llvm::ConstantFP::get(f64, 0.0), unboxed_f64_vars[ins.r0]);
                    break;
                case AUTO_OP_NULL_BOXED: {
                    emit_slot_write_epoch(ins.r0);
                    auto *cell = read_ptr(ins.r0, ins.pc);
                    auto *nr_ty = llvm::FunctionType::get(ir.getVoidTy(), {ptr, ptr}, false);
                    ir.CreateCall(ext_cb("rxvm_auto_cb_null_reg", nr_ty), {rt_arg, cell});
                    break;
                }
                case AUTO_OP_LOAD_STR: {
                    emit_slot_write_epoch(ins.r0);
                    auto *cell = read_ptr(ins.r0, ins.pc);
                    if (forge_aot) {
                        auto *lr_ty = llvm::FunctionType::get(
                            ir.getVoidTy(), {ptr, ptr, ptr, i32, i32}, false);
                        ir.CreateCall(
                            ext_cb("rxvm_auto_cb_load_rodata_str", lr_ty),
                            {rt_arg, cell, rodata_lit_ptr(ins.str_ptr, ins.str_len),
                             ir.getInt32(ins.str_len), ir.getInt32(ins.aux)});
                    } else {
                        auto *ls_ty = llvm::FunctionType::get(ir.getVoidTy(), {ptr, ptr, ptr}, false);
                        ir.CreateCall(ext_cb("rxvm_auto_cb_load_const_str", ls_ty),
                                      {rt_arg, cell, cpool_ptr_at(ins.cpool_off)});
                    }
                    break;
                }
                case AUTO_OP_SCOPY: {
                    emit_slot_write_epoch(ins.r0);
                    auto *dst = read_ptr(ins.r0, ins.pc);
                    auto *src = read_ptr(ins.r1, ins.pc);
                    auto *sc_ty = llvm::FunctionType::get(ir.getVoidTy(), {ptr, ptr, ptr}, false);
                    ir.CreateCall(ext_cb("rxvm_auto_cb_scopy_reg", sc_ty), {rt_arg, dst, src});
                    break;
                }
                case AUTO_OP_COPY: {
                    emit_slot_write_epoch(ins.r0);
                    auto *dst = read_ptr(ins.r0, ins.pc);
                    auto *src = read_ptr(ins.r1, ins.pc);
                    uint32_t tagged_pid = desc.proc_id |
                        (is_unlinked_owned_local(ins.r1) ? 0x80000000u : 0u);
                    auto *cp_ty = llvm::FunctionType::get(ir.getVoidTy(), {ptr, i32, ptr, ptr}, false);
                    ir.CreateCall(ext_cb("rxvm_auto_cb_copy_reg", cp_ty),
                                  {rt_arg, ir.getInt32(tagged_pid), dst, src});
                    break;
                }
                case AUTO_OP_ICOPY: {
                    auto *v = read_int(ins.r1, ins.pc);
                    write_int_raw(ins.r0, v, ins.pc, false, true);
                    break;
                }
                case AUTO_OP_FCOPY: {
                    auto *v = read_float(ins.r1, ins.pc);
                    write_float_raw(ins.r0, v, ins.pc, false);
                    break;
                }
                case AUTO_OP_ITOF: {
                    auto *iv = read_int(ins.r1, ins.pc);
                    llvm::Value *dv = (ins.flags & 2u)
                        ? ir.CreateSelect(ir.CreateICmpNE(iv, ir.getInt64(0)),
                                          llvm::ConstantFP::get(f64, 1.0),
                                          llvm::ConstantFP::get(f64, 0.0))
                        : ir.CreateSIToFP(iv, f64);
                    if (ins.flags & 1u) {
                        write_whole_float(ins.r0, dv, ins.pc);
                    } else {
                        write_float_raw(ins.r0, dv, ins.pc, false);
                    }
                    break;
                }
                case AUTO_OP_FTOI: {
                    uint32_t src_r = (ins.flags & 2u) ? ins.r1 : ins.r0;
                    auto *dv = read_float(src_r, ins.pc);
                    if (ins.flags & 1u) {
                        auto *nz = ir.CreateZExt(ir.CreateFCmpUNE(dv, llvm::ConstantFP::get(f64, 0.0)), i64);
                        if (ins.flags & 2u) write_whole_int(ins.r0, nz, ins.pc);
                        else write_int_raw(ins.r0, nz, ins.pc, false);
                    } else {
                        auto *in_lo = ir.CreateFCmpOGE(dv, llvm::ConstantFP::get(f64, -9223372036854775808.0));
                        auto *in_hi = ir.CreateFCmpOLT(dv, llvm::ConstantFP::get(f64, 9223372036854775808.0));
                        guard_true(ir.CreateAnd(in_lo, in_hi), ins.pc);
                        auto *ival = ir.CreateFPToSI(dv, i64);
                        guard_true(ir.CreateFCmpOEQ(dv, ir.CreateSIToFP(ival, f64)), ins.pc);
                        if (ins.flags & 2u) write_whole_int(ins.r0, ival, ins.pc);
                        else write_int_raw(ins.r0, ival, ins.pc, false);
                    }
                    break;
                }
                case AUTO_OP_FALU_RRR: {
                    auto *res = eval_falu(ins.subop, read_float(ins.r1, ins.pc), read_float(ins.r2, ins.pc));
                    write_float_raw(ins.r0, res, ins.pc, true);
                    break;
                }
                case AUTO_OP_FALU_RRF: {
                    auto *res = eval_falu(ins.subop, read_float(ins.r1, ins.pc), const_f64_bits(ins.imm));
                    write_float_raw(ins.r0, res, ins.pc, true);
                    break;
                }
                case AUTO_OP_FALU_FRR: {
                    auto *res = eval_falu(ins.subop, const_f64_bits(ins.imm), read_float(ins.r2, ins.pc));
                    write_float_raw(ins.r0, res, ins.pc, true);
                    break;
                }
                case AUTO_OP_FCMP_RRR: {
                    auto *c = eval_fcmp(ins.subop, read_float(ins.r1, ins.pc), read_float(ins.r2, ins.pc));
                    write_int_raw(ins.r0, ir.CreateZExt(c, i64), ins.pc, true);
                    break;
                }
                case AUTO_OP_FCMP_RRF: {
                    auto *c = eval_fcmp(ins.subop, read_float(ins.r1, ins.pc), const_f64_bits(ins.imm));
                    write_int_raw(ins.r0, ir.CreateZExt(c, i64), ins.pc, true);
                    break;
                }
                case AUTO_OP_FCMP_FRR: {
                    auto *c = eval_fcmp(ins.subop, const_f64_bits(ins.imm), read_float(ins.r2, ins.pc));
                    write_int_raw(ins.r0, ir.CreateZExt(c, i64), ins.pc, true);
                    break;
                }
                case AUTO_OP_FMATH: {
                    if (ins.flags & 0x80u) {
                        uint32_t mar = ins.flags & 0x7fu;
                        guard_true(ir.CreateICmpEQ(read_int(ins.r3, ins.pc), ir.getInt64(mar)), ins.pc);
                    }
                    uint32_t ar = ins.flags & 0x7fu;
                    llvm::Value *x = (ar >= 1u) ? read_float(ins.r1, ins.pc) : llvm::ConstantFP::get(f64, 0.0);
                    llvm::Value *y = (ar >= 2u) ? read_float(ins.r2, ins.pc) : llvm::ConstantFP::get(f64, 0.0);
                    auto *res = emit_fmath_call(ins.subop, x, y);
                    if (ins.r0 != UINT32_MAX) {
                        write_float_raw(ins.r0, res, ins.pc, true);
                    }
                    break;
                }
                case AUTO_OP_BTOI: {
                    uint32_t src_r = (ins.flags & 1u) ? ins.r1 : ins.r0;
                    auto *v = read_int(src_r, ins.pc);
                    auto *b = ir.CreateZExt(ir.CreateICmpNE(v, ir.getInt64(0)), i64);
                    if (ins.flags & 1u) write_whole_int(ins.r0, b, ins.pc);
                    else write_int_raw(ins.r0, b, ins.pc, false);
                    break;
                }
                case AUTO_OP_NOT: {
                    auto *v = read_int(ins.r1, ins.pc);
                    auto *b = ir.CreateZExt(ir.CreateICmpEQ(v, ir.getInt64(0)), i64);
                    write_int_raw(ins.r0, b, ins.pc, true);
                    break;
                }
                case AUTO_OP_INC_IMM: {
                    auto *v = read_int(ins.r0, ins.pc);
                    auto *ov = ir.CreateBinaryIntrinsic(
                        ins.imm >= 0 ? llvm::Intrinsic::sadd_with_overflow : llvm::Intrinsic::ssub_with_overflow,
                        v, ir.getInt64(ins.imm >= 0 ? ins.imm : -ins.imm));
                    commit_integer_result(ir.CreateNot(ir.CreateExtractValue(ov, 1)), ins.pc, [&] {
                        write_int_raw(ins.r0, ir.CreateExtractValue(ov, 0), ins.pc, false);
                    });
                    break;
                }
                case AUTO_OP_ALU_RRR:
                case AUTO_OP_ALU_RRI:
                case AUTO_OP_ALU_RIR: {
                    llvm::Value *lhs = op == AUTO_OP_ALU_RIR ? ir.getInt64(ins.imm) : read_int(ins.r1, ins.pc);
                    llvm::Value *rhs = op == AUTO_OP_ALU_RRI ? ir.getInt64(ins.imm) : read_int(ins.r2, ins.pc);
                    llvm::Value *overflow_ok = nullptr;
                    auto *res = eval_alu(ins.subop, lhs, rhs, ins.pc, overflow_ok);
                    if (overflow_ok) {
                        commit_integer_result(overflow_ok, ins.pc, [&] {
                            write_int_raw(ins.r0, res, ins.pc, guard_signal(ins.pc) == 0);
                        });
                    } else {
                        write_int_raw(ins.r0, res, ins.pc, true);
                    }
                    break;
                }
                case AUTO_OP_CMP_RRR: {
                    auto *c = eval_cmp(ins.subop, read_int(ins.r1, ins.pc), read_int(ins.r2, ins.pc));
                    write_int_raw(ins.r0, ir.CreateZExt(c, i64), ins.pc, true);
                    break;
                }
                case AUTO_OP_CMP_RRI: {
                    auto *c = eval_cmp(ins.subop, read_int(ins.r1, ins.pc), ir.getInt64(ins.imm));
                    write_int_raw(ins.r0, ir.CreateZExt(c, i64), ins.pc, true);
                    break;
                }
                case AUTO_OP_CMP_RIR: {
                    auto *c = eval_cmp(ins.subop, ir.getInt64(ins.imm), read_int(ins.r2, ins.pc));
                    write_int_raw(ins.r0, ir.CreateZExt(c, i64), ins.pc, true);
                    break;
                }
                case AUTO_OP_ICHKRNG: {
                    auto *v = read_int(ins.r0, ins.pc);
                    llvm::Value *lo = nullptr;
                    llvm::Value *hi = nullptr;
                    if (ins.flags == 1u) {
                        lo = ir.getInt64(static_cast<int64_t>(static_cast<int32_t>(ins.r1)));
                        hi = ir.getInt64(ins.imm);
                    } else if (ins.flags == 2u) {
                        lo = read_int(ins.r1, ins.pc);
                        hi = read_int(ins.r2, ins.pc);
                    } else {
                        lo = ir.getInt64(ins.imm);
                        hi = read_int(ins.r2, ins.pc);
                    }
                    auto *ok = ir.CreateAnd(ir.CreateICmpSGE(v, lo), ir.CreateICmpSLE(v, hi));
                    guard_true(ok, ins.pc);
                    break;
                }
                case AUTO_OP_ASSERT_INIT: {
                    auto *cell = read_ptr(ins.r0, ins.pc, true);
                    auto *st = ir.CreateLoad(i32, byte_gep(cell, lay.status_offset));
                    guard_true(ir.CreateICmpEQ(ir.CreateAnd(st, ir.getInt32(lay.flag_obj_uninit)),
                                               ir.getInt32(0)), ins.pc);
                    break;
                }
                case AUTO_OP_IS_INIT: {
                    auto *cell = read_ptr(ins.r1, ins.pc, true);
                    auto *st = ir.CreateLoad(i32, byte_gep(cell, lay.status_offset));
                    auto *ok = ir.CreateICmpEQ(ir.CreateAnd(st, ir.getInt32(lay.flag_obj_uninit)), ir.getInt32(0));
                    write_int_raw(ins.r0, ir.CreateZExt(ok, i64), ins.pc, true);
                    break;
                }
                case AUTO_OP_LINKATTR1: {
                    auto *root = read_cached_or_ptr(ins.r1, ins.pc);
                    llvm::Value *one_based = nullptr;
                    if (ins.flags & 2u) {
                        auto *idx_v = read_int(ins.r2, ins.pc);
                        if (ins.imm != 0) {
                            auto *ov = ir.CreateBinaryIntrinsic(
                                llvm::Intrinsic::sadd_with_overflow, idx_v, ir.getInt64(ins.imm));
                            guard_true(ir.CreateNot(ir.CreateExtractValue(ov, 1)), ins.pc);
                            one_based = ir.CreateExtractValue(ov, 0);
                        } else {
                            one_based = idx_v;
                        }
                    } else {
                        one_based = ir.getInt64(ins.imm);
                    }
                    auto *tgt = select_attr(root, one_based, ins.pc, ins.r1);
                    if (lay.obj_reserved_offset) {
                        auto *rp = byte_gep(root, lay.obj_reserved_offset);
                        ir.CreateStore(ir.CreateOr(ir.CreateLoad(i32, rp), ir.getInt32(1u)), rp);
                    }
                    invalidate_cached_obj_reg(ins.r0);
                    ir.CreateStore(tgt, slot_ptrs[ins.r0]);
                    mirror_wf_link_ptr(ins.r0, tgt);
                    if (ins.flags & 1u) elided_ref_target = tgt;
                    break;
                }
                case AUTO_OP_MINLINKATTR1:
                case AUTO_OP_MINLINKATTR1_IMM: {
                    auto *root = read_ptr(ins.r1, ins.pc, true);
                    llvm::Value *one_based = nullptr;
                    if (op == AUTO_OP_MINLINKATTR1_IMM) {
                        one_based = ir.getInt64(ins.imm);
                    } else {
                        auto *idx_v = read_int(ins.r2, ins.pc);
                        auto *ov = ir.CreateBinaryIntrinsic(llvm::Intrinsic::sadd_with_overflow, idx_v, ir.getInt64(ins.imm));
                        guard_true(ir.CreateNot(ir.CreateExtractValue(ov, 1)), ins.pc);
                        one_based = ir.CreateExtractValue(ov, 0);
                    }
                    llvm::Value *arr = nullptr, *cnt = nullptr;
                    emit_load_obj_attrs(root, arr, cnt);
                    auto *in_lo = ir.CreateICmpSGT(one_based, ir.getInt64(0));
                    auto *in_hi = ir.CreateICmpULE(one_based, cnt);
                    auto *fast_ok = ir.CreateAnd(ir.CreateAnd(in_lo, in_hi), ir.CreateIsNotNull(arr));

                    auto *fast_bb = add_bb("minlink.fast");
                    auto *slow_bb = add_bb("minlink.grow");
                    auto *done_bb = add_bb("minlink.done");
                    ir.CreateCondBr(fast_ok, fast_bb, slow_bb, hot_branch);

                    ir.SetInsertPoint(fast_bb);
                    if (lay.obj_reserved_offset) {
                        auto *rp = byte_gep(root, lay.obj_reserved_offset);
                        ir.CreateStore(ir.CreateOr(ir.CreateLoad(i32, rp), ir.getInt32(1u)), rp);
                    }
                    auto *idx0 = ir.CreateSub(one_based, ir.getInt64(1));
                    auto *tgt_fast = ir.CreateLoad(ptr, ir.CreateGEP(ptr, arr, idx0));
                    auto *fast_end = ir.GetInsertBlock();
                    ir.CreateBr(done_bb);

                    ir.SetInsertPoint(slow_bb);
                    auto *mg_ty = llvm::FunctionType::get(ptr, {ptr, ptr, i64}, false);
                    auto *tgt_slow = ir.CreateCall(ext_cb("rxvm_auto_cb_minlink_grow", mg_ty),
                                                   {rt_arg, root, one_based});
                    guard_true(ir.CreateIsNotNull(tgt_slow), ins.pc);
                    auto *slow_end = ir.GetInsertBlock();
                    ir.CreateBr(done_bb);

                    ir.SetInsertPoint(done_bb);
                    auto *tgt_phi = ir.CreatePHI(ptr, 2);
                    tgt_phi->addIncoming(tgt_fast, fast_end);
                    tgt_phi->addIncoming(tgt_slow, slow_end);
                    ir.CreateStore(tgt_phi, slot_ptrs[ins.r0]);
                    mirror_wf_link_ptr(ins.r0, tgt_phi);
                    if (ins.flags & 1u) elided_ref_target = tgt_phi;
                    break;
                }
                case AUTO_OP_ELIDED_LINKREF: {
                    if (elided_ref_target) {
                        invalidate_cached_obj_reg(ins.r0);
                        ir.CreateStore(elided_ref_target, slot_ptrs[ins.r0]);
                        mirror_wf_link_ptr(ins.r0, elided_ref_target);
                        elided_ref_target = nullptr;
                    } else {
                        branch_deopt(ins.pc);
                    }
                    break;
                }
                case AUTO_OP_LINK: {
                    auto *tgt = read_ptr(ins.r1, ins.pc, true);
                    invalidate_cached_obj_reg(ins.r0);
                    ir.CreateStore(tgt, slot_ptrs[ins.r0]);
                    mirror_wf_link_ptr(ins.r0, tgt);
                    break;
                }
                case AUTO_OP_LINKREF: {
                    auto *src = read_ptr(ins.r1, ins.pc, true);
                    auto *refc = emit_load_ref_cell(src);
                    guard_true(ir.CreateIsNotNull(refc), ins.pc);
                    auto *st = ir.CreateLoad(i32, byte_gep(refc, lay.ref_cell_state_offset));
                    auto *tgt = ir.CreateLoad(ptr, byte_gep(refc, lay.ref_cell_target_offset));
                    guard_true(ir.CreateAnd(ir.CreateICmpEQ(st, ir.getInt32(lay.ref_valid_state)),
                                            ir.CreateIsNotNull(tgt)), ins.pc);
                    invalidate_cached_obj_reg(ins.r0);
                    ir.CreateStore(tgt, slot_ptrs[ins.r0]);
                    mirror_wf_link_ptr(ins.r0, tgt);
                    break;
                }
                case AUTO_OP_REFVALID: {
                    auto *src = read_ptr(ins.r1, ins.pc, true);
                    auto *refc = emit_load_ref_cell(src);
                    auto *has_c = add_bb("rv.chk");
                    auto *done_rv = add_bb("rv.done");
                    auto *cur_bb = ir.GetInsertBlock();
                    ir.CreateCondBr(ir.CreateIsNotNull(refc), has_c, done_rv);
                    ir.SetInsertPoint(has_c);
                    auto *st = ir.CreateLoad(i32, byte_gep(refc, lay.ref_cell_state_offset));
                    auto *tgt = ir.CreateLoad(ptr, byte_gep(refc, lay.ref_cell_target_offset));
                    auto *v_ok = ir.CreateZExt(ir.CreateAnd(
                        ir.CreateICmpEQ(st, ir.getInt32(lay.ref_valid_state)),
                        ir.CreateIsNotNull(tgt)), i64);
                    ir.CreateBr(done_rv);
                    ir.SetInsertPoint(done_rv);
                    auto *res = ir.CreatePHI(i64, 2);
                    res->addIncoming(ir.getInt64(0), cur_bb);
                    res->addIncoming(v_ok, has_c);
                    write_reference_test(ins.r0, res, ins.pc);
                    break;
                }
                case AUTO_OP_REFSAME: {
                    auto *lhs = read_ptr(ins.r1, ins.pc, true);
                    auto *rhs = read_ptr(ins.r2, ins.pc, true);
                    auto *c1 = emit_load_ref_cell(lhs);
                    auto *c2 = emit_load_ref_cell(rhs);
                    auto *same = ir.CreateAnd(ir.CreateIsNotNull(c1), ir.CreateICmpEQ(c1, c2));
                    write_reference_test(ins.r0, ir.CreateZExt(same, i64), ins.pc);
                    break;
                }
                case AUTO_OP_UNLINK:
                    invalidate_cached_obj_reg(ins.r0);
                    reset_slot_ptr(ins.r0);
                    break;
                case AUTO_OP_UNLINK2:
                    invalidate_cached_obj_reg(ins.r0);
                    invalidate_cached_obj_reg(ins.r1);
                    reset_slot_ptr(ins.r0);
                    reset_slot_ptr(ins.r1);
                    break;
                case AUTO_OP_ISETATTR1: {
                    auto *root = read_cached_or_ptr(ins.r0, ins.pc);
                    llvm::Value *one_based = nullptr;
                    llvm::Value *val = nullptr;
                    if (ins.flags == 1u) {
                        one_based = read_int(ins.r1, ins.pc);
                        val = read_int(ins.r2, ins.pc);
                    } else if (ins.flags == 2u) {
                        one_based = ir.getInt64(static_cast<int64_t>(ins.r1));
                        val = ir.getInt64(ins.imm);
                    } else if (ins.flags == 3u) {
                        one_based = read_int(ins.r1, ins.pc);
                        val = ir.getInt64(ins.imm);
                    } else {
                        one_based = ir.getInt64(ins.imm);
                        val = read_int(ins.r2, ins.pc);
                    }
                    auto *tgt = select_attr(root, one_based, ins.pc, ins.r0);
                    emit_store_cell_int(tgt, val, false);
                    if (ins.flags == 0u && ins.imm >= 1) {
                        emit_attr_bucket_bump(static_cast<uint32_t>(ins.imm - 1));
                    } else if (ins.flags == 2u && ins.r1 >= 1u) {
                        emit_attr_bucket_bump(ins.r1 - 1u);
                    } else {
                        emit_global_epoch_bump();
                    }
                    break;
                }
                case AUTO_OP_IGETATTR1: {
                    auto *root = read_cached_or_ptr(ins.r2, ins.pc);
                    llvm::Value *one_based = (ins.flags == 1u)
                        ? read_int(ins.r1, ins.pc) : static_cast<llvm::Value *>(ir.getInt64(ins.imm));
                    auto *tgt = select_attr(root, one_based, ins.pc, ins.r2);
                    auto *val = emit_load_cell_int(tgt);
                    write_int_raw(ins.r0, val, ins.pc, false);
                    if (!is_any_unboxed(ins.r0)) clear_cached_obj();
                    break;
                }
                case AUTO_OP_FSETATTR1: {
                    auto *root = read_cached_or_ptr(ins.r0, ins.pc);
                    llvm::Value *one_based = nullptr;
                    llvm::Value *val = nullptr;
                    if (ins.flags == 1u) {
                        one_based = read_int(ins.r1, ins.pc);
                        val = read_float(ins.r2, ins.pc);
                    } else if (ins.flags == 2u) {
                        one_based = ir.getInt64(static_cast<int64_t>(ins.r1));
                        val = const_f64_bits(ins.imm);
                    } else if (ins.flags == 3u) {
                        one_based = read_int(ins.r1, ins.pc);
                        val = const_f64_bits(ins.imm);
                    } else {
                        one_based = ir.getInt64(ins.imm);
                        val = read_float(ins.r2, ins.pc);
                    }
                    auto *tgt = select_attr(root, one_based, ins.pc, ins.r0);
                    emit_store_cell_float(tgt, val, false);
                    if (ins.flags == 0u && ins.imm >= 1) {
                        emit_attr_bucket_bump(static_cast<uint32_t>(ins.imm - 1));
                    } else if (ins.flags == 2u && ins.r1 >= 1u) {
                        emit_attr_bucket_bump(ins.r1 - 1u);
                    } else {
                        emit_global_epoch_bump();
                    }
                    break;
                }
                case AUTO_OP_FGETATTR1: {
                    auto *root = read_cached_or_ptr(ins.r2, ins.pc);
                    llvm::Value *one_based = (ins.flags == 1u)
                        ? read_int(ins.r1, ins.pc) : static_cast<llvm::Value *>(ir.getInt64(ins.imm));
                    auto *tgt = select_attr(root, one_based, ins.pc, ins.r2);
                    auto *val = emit_load_cell_float(tgt);
                    write_float_raw(ins.r0, val, ins.pc, false);
                    if (!is_any_unboxed(ins.r0)) clear_cached_obj();
                    break;
                }
                case AUTO_OP_IGETUNLINK: {
                    auto *src = read_ptr(ins.r1, ins.pc, true);
                    auto *val = emit_load_cell_int(src);
                    invalidate_cached_obj_reg(ins.r1);
                    reset_slot_ptr(ins.r1);
                    write_int_raw(ins.r0, val, ins.pc, false);
                    break;
                }
                case AUTO_OP_ISETUNLINK: {
                    emit_slot_write_epoch(ins.r0);
                    auto *dst = read_ptr(ins.r0, ins.pc, true);
                    auto *val = read_int(ins.r1, ins.pc);
                    emit_store_cell_int(dst, val, false);
                    reset_slot_ptr(ins.r0);
                    break;
                }
                case AUTO_OP_ISETUNLINK2: {
                    emit_slot_write_epoch(ins.r0);
                    auto *dst = read_ptr(ins.r0, ins.pc, true);
                    auto *val = read_int(ins.r1, ins.pc);
                    emit_store_cell_int(dst, val, false);
                    reset_slot_ptr(ins.r0);
                    reset_slot_ptr(ins.r2);
                    break;
                }
                case AUTO_OP_ILOADSETUNLINK2: {
                    auto *imm_v = ir.getInt64(ins.imm);
                    write_int_raw(ins.r0, imm_v, ins.pc, true);
                    emit_slot_write_epoch(ins.r1);
                    auto *dst = read_ptr(ins.r1, ins.pc, true);
                    emit_store_cell_int(dst, imm_v, false);
                    reset_slot_ptr(ins.r1);
                    reset_slot_ptr(ins.r3);
                    break;
                }
                case AUTO_OP_GETATTRS: {
                    auto *src = read_ptr(ins.r1, ins.pc, true);
                    llvm::Value *arr = nullptr, *cnt = nullptr;
                    emit_load_obj_attrs(src, arr, cnt);
                    (void)arr;
                    auto *res = ins.imm == 0 ? cnt : ir.CreateAdd(cnt, ir.getInt64(ins.imm));
                    write_int_raw(ins.r0, res, ins.pc, true);
                    break;
                }
                case AUTO_OP_MINATTRS: {
                    auto *root = read_ptr(ins.r0, ins.pc, true);
                    llvm::Value *target = nullptr;
                    if (ins.flags == 0u) {
                        target = ir.getInt64(ins.imm);
                    } else {
                        auto *idx_v = read_int(ins.r1, ins.pc);
                        if (ins.imm == 0) {
                            target = idx_v;
                        } else {
                            auto *ov = ir.CreateBinaryIntrinsic(
                                llvm::Intrinsic::sadd_with_overflow, idx_v, ir.getInt64(ins.imm));
                            guard_true(ir.CreateNot(ir.CreateExtractValue(ov, 1)), ins.pc);
                            target = ir.CreateExtractValue(ov, 0);
                        }
                    }
                    llvm::Value *arr = nullptr, *cnt = nullptr;
                    emit_load_obj_attrs(root, arr, cnt);
                    auto *is_zero = ir.CreateICmpEQ(target, ir.getInt64(0));
                    auto *pos_fits = ir.CreateAnd(
                        ir.CreateICmpSGT(target, ir.getInt64(0)),
                        ir.CreateAnd(ir.CreateICmpULE(target, cnt), ir.CreateIsNotNull(arr)));
                    auto *fast_ok = ir.CreateOr(is_zero, pos_fits);

                    auto *done_bb = add_bb("minattrs.done");
                    auto *grow_bb = add_bb("minattrs.grow");
                    ir.CreateCondBr(fast_ok, done_bb, grow_bb, hot_branch);

                    ir.SetInsertPoint(grow_bb);
                    auto *mg_ty = llvm::FunctionType::get(ptr, {ptr, ptr, i64}, false);
                    auto *grown = ir.CreateCall(ext_cb("rxvm_auto_cb_minlink_grow", mg_ty),
                                                {rt_arg, root, target});
                    guard_true(ir.CreateIsNotNull(grown), ins.pc);
                    ir.CreateBr(done_bb);

                    ir.SetInsertPoint(done_bb);
                    break;
                }
                case AUTO_OP_SETATTRS: {
                    auto *root = read_ptr(ins.r0, ins.pc, true);
                    llvm::Value *target = nullptr;
                    if (ins.flags == 0u) {
                        target = ir.getInt64(ins.imm);
                    } else {
                        auto *idx_v = read_int(ins.r1, ins.pc);
                        if (ins.imm == 0) {
                            target = idx_v;
                        } else {
                            auto *ov = ir.CreateBinaryIntrinsic(
                                llvm::Intrinsic::sadd_with_overflow, idx_v, ir.getInt64(ins.imm));
                            guard_true(ir.CreateNot(ir.CreateExtractValue(ov, 1)), ins.pc);
                            target = ir.CreateExtractValue(ov, 0);
                        }
                    }
                    llvm::Value *arr = nullptr, *cnt = nullptr;
                    emit_load_obj_attrs(root, arr, cnt);
                    auto *non_neg = ir.CreateICmpSGE(target, ir.getInt64(0));
                    auto *same_cnt = ir.CreateICmpEQ(target, cnt);
                    auto *arr_ok = ir.CreateOr(ir.CreateICmpEQ(target, ir.getInt64(0)), ir.CreateIsNotNull(arr));
                    auto *fast_ok = ir.CreateAnd(non_neg, ir.CreateAnd(same_cnt, arr_ok));

                    auto *done_bb = add_bb("setattrs.done");
                    auto *slow_bb = add_bb("setattrs.slow");
                    ir.CreateCondBr(fast_ok, done_bb, slow_bb, hot_branch);

                    ir.SetInsertPoint(slow_bb);
                    guard_true(non_neg, ins.pc);
                    auto *hlp_ty = llvm::FunctionType::get(
                        i32, {ptr, i32, i32, i32, ptr, ptr, ptr, ptr, i64}, false);
                    auto *np = llvm::ConstantPointerNull::get(ptr);
                    auto *rc = ir.CreateCall(
                        ext_cb("rxvm_auto_cb_exec_helper", hlp_ty),
                        {rt_arg, ir.getInt32(desc.proc_id), ir.getInt32(ins.pc),
                         ir.getInt32(ins.aux | (16u << 24)),
                         root, np, np, np, target});
                    guard_true(ir.CreateICmpEQ(rc, ir.getInt32(0)), ins.pc);
                    ir.CreateBr(done_bb);

                    ir.SetInsertPoint(done_bb);
                    break;
                }
                case AUTO_OP_SETTP: {
                    const uint32_t uimm = static_cast<uint32_t>(ins.imm);
                    if (!((uimm & 0x300u) != 0u && (uimm & ~0x300u) == 0u)) {
                        emit_slot_write_epoch(ins.r0);
                    }
                    auto *cell = read_ptr(ins.r0, ins.pc, true);
                    emit_settp(cell, ins.imm);
                    if ((uimm & UINT32_C(0x00800000)) != 0u) {
                        if (desc.needs_warm_frame) {
                            auto *wf = ir.CreateLoad(ptr, wf_var);
                            auto *rf_ptr = byte_gep(wf, lay.frame_ref_flags_offset);
                            auto *rf_old = ir.CreateLoad(i8, rf_ptr);
                            ir.CreateStore(ir.CreateOr(rf_old, ir.getInt8(RXVM_JIT_HEAP_HANDLE_DIRTY)), rf_ptr);
                        }
                        auto *hlp_ty = llvm::FunctionType::get(
                            i32, {ptr, i32, i32, i32, ptr, ptr, ptr, ptr, i64}, false);
                        auto *np = llvm::ConstantPointerNull::get(ptr);
                        (void)ir.CreateCall(
                            ext_cb("rxvm_auto_cb_exec_helper", hlp_ty),
                            {rt_arg, ir.getInt32(desc.proc_id), ir.getInt32(ins.pc),
                             ir.getInt32(ins.aux),
                             cell, np, np, np, ir.getInt64(ins.imm)});
                    }
                    break;
                }
                case AUTO_OP_GETANDTP: {
                    auto *src = read_ptr(ins.r1, ins.pc, true);
                    auto *st = ir.CreateLoad(i32, byte_gep(src, lay.status_offset));
                    uint32_t m = static_cast<uint32_t>(ins.imm) & lay.flag_readable_mask;
                    auto *res = ir.CreateZExt(ir.CreateAnd(st, ir.getInt32(m)), i64);
                    write_int_raw(ins.r0, res, ins.pc, true);
                    break;
                }
                case AUTO_OP_SEQ_CONST: {
                    auto *src = read_ptr(ins.r1, ins.pc, true);
                    llvm::Value *eq = nullptr;
                    if (ins.str_len <= 8) {
                        auto *k = ir.CreateLoad(i8, byte_gep(src, lay.kind_offset));
                        auto *is_sso = ir.CreateICmpEQ(k, ir.getInt8(kKindSso));
                        auto *is_str = ir.CreateICmpEQ(k, ir.getInt8(kKindStr));
                        auto *is_cstr = ir.CreateICmpEQ(k, ir.getInt8(kKindCStr));
                        auto *is_obj = ir.CreateICmpEQ(k, ir.getInt8(kKindObj));
                        auto *sso_bb = add_bb("seq.sso");
                        auto *chk_str_bb = add_bb("seq.chkstr");
                        auto *str_bb = add_bb("seq.str");
                        auto *cstr_bb = add_bb("seq.cstr");
                        auto *other_bb = add_bb("seq.other");
                        auto *obj_bb = add_bb("seq.obj");
                        auto *cmp_bb = add_bb("seq.cmp");
                        auto *done_bb = add_bb("seq.done");
                        ir.CreateCondBr(is_sso, sso_bb, chk_str_bb);

                        ir.SetInsertPoint(sso_bb);
                        auto *sp_sso = byte_gep(src, lay.sso_data_offset);
                        auto *sl_sso = ir.CreateZExt(ir.CreateLoad(i8, byte_gep(src, lay.sso_byte_len_offset)), i32);
                        ir.CreateBr(cmp_bb);

                        ir.SetInsertPoint(chk_str_bb);
                        ir.CreateCondBr(is_str, str_bb, cstr_bb);

                        ir.SetInsertPoint(str_bb);
                        auto *sbox = ir.CreateLoad(ptr, byte_gep(src, lay.string_value_offset));
                        auto *sbox_ok = ir.CreateIsNotNull(sbox);
                        auto *str_ld = add_bb("seq.str.ld");
                        ir.CreateCondBr(sbox_ok, str_ld, other_bb, hot_branch);
                        ir.SetInsertPoint(str_ld);
                        auto *sp_s = byte_gep(sbox, lay.str_box_data_offset);
                        auto *sl_s = ir.CreateLoad(i32, byte_gep(sbox, lay.str_box_byte_len_offset));
                        ir.CreateBr(cmp_bb);

                        ir.SetInsertPoint(cstr_bb);
                        auto *cstr_ld = add_bb("seq.cstr.ld");
                        ir.CreateCondBr(is_cstr, cstr_ld, other_bb, hot_branch);
                        ir.SetInsertPoint(cstr_ld);
                        auto *sp_c = ir.CreateLoad(ptr, byte_gep(src, lay.string_value_offset));
                        auto *sl_c = ir.CreateLoad(i32, byte_gep(src, lay.string_length_offset));
                        ir.CreateBr(cmp_bb);

                        ir.SetInsertPoint(other_bb);
                        ir.CreateCondBr(is_obj, obj_bb, cmp_bb, cold_branch);

                        ir.SetInsertPoint(obj_bb);
                        auto *fn_ty = llvm::FunctionType::get(i32, {ptr, ptr, i32}, false);
                        auto *r_obj = ir.CreateCall(ext_cb("rxvm_auto_cb_seq_const_slow", fn_ty),
                            {src, lit_bytes_ptr(ins), ir.getInt32(ins.str_len)});
                        auto *eq_obj = ir.CreateICmpNE(r_obj, ir.getInt32(0));
                        ir.CreateBr(done_bb);

                        ir.SetInsertPoint(cmp_bb);
                        auto *sp = ir.CreatePHI(ptr, 4);
                        sp->addIncoming(sp_sso, sso_bb);
                        sp->addIncoming(sp_s, str_ld);
                        sp->addIncoming(sp_c, cstr_ld);
                        sp->addIncoming(llvm::ConstantPointerNull::get(ptr), other_bb);
                        auto *slen = ir.CreatePHI(i32, 4);
                        slen->addIncoming(sl_sso, sso_bb);
                        slen->addIncoming(sl_s, str_ld);
                        slen->addIncoming(sl_c, cstr_ld);
                        slen->addIncoming(ir.getInt32(0), other_bb);

                        auto *len_ok = ir.CreateICmpEQ(slen, ir.getInt32(ins.str_len));
                        if (ins.str_len == 0) {
                            ir.CreateBr(done_bb);
                            ir.SetInsertPoint(done_bb);
                            auto *phi0 = ir.CreatePHI(ir.getInt1Ty(), 2);
                            phi0->addIncoming(eq_obj, obj_bb);
                            phi0->addIncoming(len_ok, cmp_bb);
                            eq = phi0;
                        } else {
                            auto *chk_bb = add_bb("seq.bytes");
                            ir.CreateCondBr(ir.CreateAnd(len_ok, ir.CreateIsNotNull(sp)), chk_bb, done_bb);
                            ir.SetInsertPoint(chk_bb);
                            auto *beq = emit_fast_bytes_eq(sp, ins.str_ptr, ins.str_len);
                            ir.CreateBr(done_bb);
                            ir.SetInsertPoint(done_bb);
                            auto *phi = ir.CreatePHI(ir.getInt1Ty(), 3);
                            phi->addIncoming(eq_obj, obj_bb);
                            phi->addIncoming(ir.getFalse(), cmp_bb);
                            phi->addIncoming(beq, chk_bb);
                            eq = phi;
                        }
                        open = true;
                    } else {
                        auto *fn_ty = llvm::FunctionType::get(i32, {ptr, ptr, i32}, false);
                        auto *r = ir.CreateCall(ext_cb("rxvm_auto_cb_seq_const_slow", fn_ty),
                            {src, lit_bytes_ptr(ins), ir.getInt32(ins.str_len)});
                        eq = ir.CreateICmpNE(r, ir.getInt32(0));
                    }
                    if (ins.subop != 0) eq = ir.CreateNot(eq);
                    write_int_raw(ins.r0, ir.CreateZExt(eq, i64), ins.pc, true);
                    break;
                }
                case AUTO_OP_REQ_FAST_CONST: {
                    auto *src = read_ptr(ins.r1, ins.pc, true);
                    llvm::Value *eq = nullptr;
                    if ((ins.flags & 1u) && ins.str_len <= 8) {
                        auto *k = ir.CreateLoad(i8, byte_gep(src, lay.kind_offset));
                        auto *is_sso = ir.CreateICmpEQ(k, ir.getInt8(kKindSso));
                        auto *is_str = ir.CreateICmpEQ(k, ir.getInt8(kKindStr));
                        auto *is_cstr = ir.CreateICmpEQ(k, ir.getInt8(kKindCStr));
                        auto *is_obj = ir.CreateICmpEQ(k, ir.getInt8(kKindObj));
                        auto *sso_bb = add_bb("req.sso");
                        auto *chk_str_bb = add_bb("req.chkstr");
                        auto *str_bb = add_bb("req.str");
                        auto *cstr_bb = add_bb("req.cstr");
                        auto *other_bb = add_bb("req.other");
                        auto *obj_bb = add_bb("req.obj");
                        auto *cmp_bb = add_bb("req.cmp");
                        ir.CreateCondBr(is_sso, sso_bb, chk_str_bb);

                        ir.SetInsertPoint(sso_bb);
                        auto *sp_sso = byte_gep(src, lay.sso_data_offset);
                        auto *sl_sso = ir.CreateZExt(ir.CreateLoad(i8, byte_gep(src, lay.sso_byte_len_offset)), i32);
                        ir.CreateBr(cmp_bb);

                        ir.SetInsertPoint(chk_str_bb);
                        ir.CreateCondBr(is_str, str_bb, cstr_bb);

                        ir.SetInsertPoint(str_bb);
                        auto *sbox = ir.CreateLoad(ptr, byte_gep(src, lay.string_value_offset));
                        auto *str_ld = add_bb("req.str.ld");
                        ir.CreateCondBr(ir.CreateIsNotNull(sbox), str_ld, other_bb, hot_branch);
                        ir.SetInsertPoint(str_ld);
                        auto *sp_s = byte_gep(sbox, lay.str_box_data_offset);
                        auto *sl_s = ir.CreateLoad(i32, byte_gep(sbox, lay.str_box_byte_len_offset));
                        ir.CreateBr(cmp_bb);

                        ir.SetInsertPoint(cstr_bb);
                        auto *cstr_ld = add_bb("req.cstr.ld");
                        ir.CreateCondBr(is_cstr, cstr_ld, other_bb, hot_branch);
                        ir.SetInsertPoint(cstr_ld);
                        auto *sp_c = ir.CreateLoad(ptr, byte_gep(src, lay.string_value_offset));
                        auto *sl_c = ir.CreateLoad(i32, byte_gep(src, lay.string_length_offset));
                        ir.CreateBr(cmp_bb);

                        ir.SetInsertPoint(other_bb);
                        ir.CreateCondBr(is_obj, obj_bb, cmp_bb, cold_branch);

                        ir.SetInsertPoint(obj_bb);
                        auto *fn_ty_o = llvm::FunctionType::get(i32, {ptr, ptr, i32, i32}, false);
                        auto *r_obj = ir.CreateCall(ext_cb("rxvm_auto_cb_req_const_slow", fn_ty_o),
                            {src, lit_bytes_ptr(ins), ir.getInt32(ins.str_len), ir.getInt32(1)});
                        auto *eq_obj = ir.CreateICmpNE(r_obj, ir.getInt32(0));

                        ir.SetInsertPoint(cmp_bb);
                        auto *sp = ir.CreatePHI(ptr, 4);
                        sp->addIncoming(sp_sso, sso_bb);
                        sp->addIncoming(sp_s, str_ld);
                        sp->addIncoming(sp_c, cstr_ld);
                        sp->addIncoming(llvm::ConstantPointerNull::get(ptr), other_bb);
                        auto *slen = ir.CreatePHI(i32, 4);
                        slen->addIncoming(sl_sso, sso_bb);
                        slen->addIncoming(sl_s, str_ld);
                        slen->addIncoming(sl_c, cstr_ld);
                        slen->addIncoming(ir.getInt32(0), other_bb);

                        if (ins.str_len == 0) {
                            auto *empty = ir.CreateICmpEQ(slen, ir.getInt32(0));
                            auto *nonempty_bb = add_bb("req.ne0");
                            auto *slow_bb = add_bb("req.sp0");
                            auto *done_bb = add_bb("req.done0");
                            ir.SetInsertPoint(obj_bb);
                            ir.CreateBr(done_bb);
                            ir.SetInsertPoint(cmp_bb);
                            ir.CreateCondBr(empty, done_bb, nonempty_bb);
                            ir.SetInsertPoint(nonempty_bb);
                            auto *c0 = ir.CreateLoad(i8, sp);
                            ir.CreateCondBr(ir.CreateICmpEQ(c0, ir.getInt8(' ')), slow_bb, done_bb, cold_branch);
                            ir.SetInsertPoint(slow_bb);
                            auto *fn_ty = llvm::FunctionType::get(i32, {ptr, ptr, i32, i32}, false);
                            auto *r = ir.CreateCall(ext_cb("rxvm_auto_cb_req_const_slow", fn_ty),
                                {src, lit_bytes_ptr(ins), ir.getInt32(0), ir.getInt32(1)});
                            auto *s_eq = ir.CreateICmpNE(r, ir.getInt32(0));
                            ir.CreateBr(done_bb);
                            ir.SetInsertPoint(done_bb);
                            auto *phi = ir.CreatePHI(ir.getInt1Ty(), 4);
                            phi->addIncoming(eq_obj, obj_bb);
                            phi->addIncoming(ir.getTrue(), cmp_bb);
                            phi->addIncoming(ir.getFalse(), nonempty_bb);
                            phi->addIncoming(s_eq, slow_bb);
                            eq = phi;
                        } else {
                            auto *ge_len = ir.CreateAnd(ir.CreateICmpUGE(slen, ir.getInt32(ins.str_len)),
                                                        ir.CreateIsNotNull(sp));
                            auto *pfx_bb = add_bb("req.pfx");
                            auto *trail_bb = add_bb("req.trail");
                            auto *done_bb = add_bb("req.done");
                            ir.SetInsertPoint(obj_bb);
                            ir.CreateBr(done_bb);
                            ir.SetInsertPoint(cmp_bb);
                            ir.CreateCondBr(ge_len, pfx_bb, done_bb);
                            ir.SetInsertPoint(pfx_bb);
                            auto *beq = emit_fast_bytes_eq(sp, ins.str_ptr, ins.str_len);
                            auto *exact = ir.CreateICmpEQ(slen, ir.getInt32(ins.str_len));
                            auto *exact_bb = add_bb("req.lenchk");
                            ir.CreateCondBr(beq, exact_bb, done_bb);
                            ir.SetInsertPoint(exact_bb);
                            ir.CreateCondBr(exact, done_bb, trail_bb, hot_branch);
                            ir.SetInsertPoint(trail_bb);
                            auto *fn_ty = llvm::FunctionType::get(i32, {ptr, ptr, i32, i32}, false);
                            auto *r = ir.CreateCall(ext_cb("rxvm_auto_cb_req_const_slow", fn_ty),
                                {src, lit_bytes_ptr(ins), ir.getInt32(ins.str_len), ir.getInt32(1)});
                            auto *s_eq = ir.CreateICmpNE(r, ir.getInt32(0));
                            ir.CreateBr(done_bb);
                            ir.SetInsertPoint(done_bb);
                            auto *phi = ir.CreatePHI(ir.getInt1Ty(), 5);
                            phi->addIncoming(eq_obj, obj_bb);
                            phi->addIncoming(ir.getFalse(), cmp_bb);
                            phi->addIncoming(ir.getFalse(), pfx_bb);
                            phi->addIncoming(ir.getTrue(), exact_bb);
                            phi->addIncoming(s_eq, trail_bb);
                            eq = phi;
                        }
                        open = true;
                    } else {
                        auto *fn_ty = llvm::FunctionType::get(i32, {ptr, ptr, i32, i32}, false);
                        auto *r = ir.CreateCall(ext_cb("rxvm_auto_cb_req_const_slow", fn_ty),
                            {src, lit_bytes_ptr(ins), ir.getInt32(ins.str_len),
                             ir.getInt32((ins.flags & 1u) ? 1 : 0)});
                        eq = ir.CreateICmpNE(r, ir.getInt32(0));
                    }
                    if (ins.subop != 0) eq = ir.CreateNot(eq);
                    write_int_raw(ins.r0, ir.CreateZExt(eq, i64), ins.pc, true);
                    break;
                }
                case AUTO_OP_STRLEN: {
                    auto *src = read_ptr(ins.r1, ins.pc, true);
                    auto *k = ir.CreateLoad(i8, byte_gep(src, lay.kind_offset));
                    auto *fl = ir.CreateLoad(i32, byte_gep(src, lay.status_offset));
                    auto *sso_bb = add_bb("strlen.sso");
                    auto *sso_ok = add_bb("strlen.sso.ok");
                    auto *chk_str_bb = add_bb("strlen.chkstr");
                    auto *str_bb = add_bb("strlen.str");
                    auto *cstr_bb = add_bb("strlen.cstr");
                    auto *other_bb = add_bb("strlen.other");
                    auto *slow_bb = add_bb("strlen.slow");
                    auto *done_bb = add_bb("strlen.done");

                    ir.CreateCondBr(ir.CreateICmpEQ(k, ir.getInt8(kKindSso)), sso_bb, chk_str_bb);

                    ir.SetInsertPoint(sso_bb);
                    auto *sso_bytes = ir.CreateLoad(i8, byte_gep(src, lay.sso_byte_len_offset));
                    llvm::Value *sso_valid = ir.getTrue();
                    if (lay.utf8_valid_count_mask) {
                        auto *m = ir.getInt32(lay.utf8_valid_count_mask);
                        sso_valid = ir.CreateOr(ir.CreateICmpEQ(sso_bytes, ir.getInt8(0)),
                                                ir.CreateICmpEQ(ir.CreateAnd(fl, m), m));
                    }
                    ir.CreateCondBr(sso_valid, sso_ok, slow_bb, hot_branch);
                    ir.SetInsertPoint(sso_ok);
                    auto *sso_chars = lay.utf8_valid_count_mask
                        ? ir.CreateZExt(ir.CreateLoad(i8, byte_gep(src, lay.sso_char_len_offset)), i64)
                        : ir.CreateZExt(sso_bytes, i64);
                    ir.CreateBr(done_bb);

                    ir.SetInsertPoint(chk_str_bb);
                    ir.CreateCondBr(ir.CreateICmpEQ(k, ir.getInt8(kKindStr)), str_bb, cstr_bb);

                    ir.SetInsertPoint(str_bb);
                    auto *sbox = ir.CreateLoad(ptr, byte_gep(src, lay.string_value_offset));
                    auto *str_chk = add_bb("strlen.str.chk");
                    ir.CreateCondBr(ir.CreateIsNotNull(sbox), str_chk, other_bb, hot_branch);
                    ir.SetInsertPoint(str_chk);
                    auto *s_bytes = ir.CreateLoad(i32, byte_gep(sbox, lay.str_box_byte_len_offset));
                    llvm::Value *s_valid = ir.getTrue();
                    if (lay.utf8_valid_count_mask) {
                        auto *m = ir.getInt32(lay.utf8_valid_count_mask);
                        s_valid = ir.CreateOr(ir.CreateICmpEQ(s_bytes, ir.getInt32(0)),
                                              ir.CreateICmpEQ(ir.CreateAnd(fl, m), m));
                    }
                    auto *str_ok = add_bb("strlen.str.ok");
                    ir.CreateCondBr(s_valid, str_ok, slow_bb, hot_branch);
                    ir.SetInsertPoint(str_ok);
                    auto *s_chars = lay.utf8_valid_count_mask
                        ? ir.CreateZExt(ir.CreateLoad(i32, byte_gep(sbox, lay.str_box_char_len_offset)), i64)
                        : ir.CreateZExt(s_bytes, i64);
                    ir.CreateBr(done_bb);

                    ir.SetInsertPoint(cstr_bb);
                    if (!lay.utf8_valid_count_mask || lay.string_chars_offset != 0u) {
                        auto *cstr_ok = add_bb("strlen.cstr.ok");
                        ir.CreateCondBr(ir.CreateICmpEQ(k, ir.getInt8(kKindCStr)), cstr_ok, other_bb, hot_branch);
                        ir.SetInsertPoint(cstr_ok);
                        uint32_t coff = lay.utf8_valid_count_mask ? lay.string_chars_offset : lay.string_length_offset;
                        auto *c_chars = ir.CreateZExt(ir.CreateLoad(i32, byte_gep(src, coff)), i64);
                        ir.CreateBr(done_bb);

                        ir.SetInsertPoint(other_bb);
                        ir.CreateCondBr(ir.CreateICmpEQ(k, ir.getInt8(kKindObj)), slow_bb, done_bb, cold_branch);

                        ir.SetInsertPoint(slow_bb);
                        auto *nullp = llvm::ConstantPointerNull::get(ptr);
                        auto *hlp_ty = llvm::FunctionType::get(i32, {ptr, i32, i32, i32, ptr, ptr, ptr, ptr, i64}, false);
                        auto *rc = ir.CreateCall(ext_cb("rxvm_auto_cb_exec_helper", hlp_ty),
                            {rt_arg, ir.getInt32(desc.proc_id), ir.getInt32(ins.pc), ir.getInt32(ins.aux),
                             src, nullp, nullp, nullp, ir.getInt64(0)});
                        guard_true(ir.CreateICmpSGE(rc, ir.getInt32(0)), ins.pc);
                        auto *slow_end = ir.GetInsertBlock();
                        auto *chars_s = ir.CreateZExt(rc, i64);
                        ir.CreateBr(done_bb);

                        ir.SetInsertPoint(done_bb);
                        open = true;
                        auto *phi = ir.CreatePHI(i64, 5);
                        phi->addIncoming(sso_chars, sso_ok);
                        phi->addIncoming(s_chars, str_ok);
                        phi->addIncoming(c_chars, cstr_ok);
                        phi->addIncoming(ir.getInt64(0), other_bb);
                        phi->addIncoming(chars_s, slow_end);
                        write_int_raw(ins.r0, phi, ins.pc, false);
                    } else {
                        ir.CreateCondBr(ir.CreateICmpEQ(k, ir.getInt8(kKindCStr)), slow_bb, other_bb);

                        ir.SetInsertPoint(other_bb);
                        ir.CreateCondBr(ir.CreateICmpEQ(k, ir.getInt8(kKindObj)), slow_bb, done_bb, cold_branch);

                        ir.SetInsertPoint(slow_bb);
                        auto *nullp = llvm::ConstantPointerNull::get(ptr);
                        auto *hlp_ty = llvm::FunctionType::get(i32, {ptr, i32, i32, i32, ptr, ptr, ptr, ptr, i64}, false);
                        auto *rc = ir.CreateCall(ext_cb("rxvm_auto_cb_exec_helper", hlp_ty),
                            {rt_arg, ir.getInt32(desc.proc_id), ir.getInt32(ins.pc), ir.getInt32(ins.aux),
                             src, nullp, nullp, nullp, ir.getInt64(0)});
                        guard_true(ir.CreateICmpSGE(rc, ir.getInt32(0)), ins.pc);
                        auto *slow_end = ir.GetInsertBlock();
                        auto *chars_s = ir.CreateZExt(rc, i64);
                        ir.CreateBr(done_bb);

                        ir.SetInsertPoint(done_bb);
                        open = true;
                        auto *phi = ir.CreatePHI(i64, 4);
                        phi->addIncoming(sso_chars, sso_ok);
                        phi->addIncoming(s_chars, str_ok);
                        phi->addIncoming(ir.getInt64(0), other_bb);
                        phi->addIncoming(chars_s, slow_end);
                        write_int_raw(ins.r0, phi, ins.pc, false);
                    }
                    break;
                }
                case AUTO_OP_BLEN_REG: {
                    auto *src = read_ptr(ins.r1, ins.pc, true);
                    llvm::Value *bp = nullptr, *bl = nullptr;
                    emit_load_bin_view(src, bp, bl);
                    (void)bp;
                    write_int_raw(ins.r0, bl, ins.pc, true);
                    break;
                }
                // Like rxvm_binary_range and rxvm_packed_range, use the
                // logical extent even when a provider owns the payload.
                // A representation check here would fabricate a range fault.
                case AUTO_OP_BGET: {
                    auto *src = read_ptr(ins.r1, ins.pc, true);
                    auto *off = read_int(ins.r2, ins.pc);
                    llvm::Value *bp = nullptr, *bl = nullptr;
                    emit_load_bin_view(src, bp, bl);
                    const uint32_t w = ins.subop;
                    auto *in_rng = ir.CreateAnd(
                        ir.CreateICmpSGE(off, ir.getInt64(0)),
                        ir.CreateAnd(ir.CreateICmpUGE(bl, ir.getInt64(w)),
                                     ir.CreateICmpULE(off, ir.CreateSub(bl, ir.getInt64(w)))));
                    guard_true(ir.CreateAnd(in_rng, ir.CreateIsNotNull(bp)), ins.pc);
                    auto *addr = ir.CreateGEP(i8, bp, off);
                    llvm::Value *res = nullptr;
                    if (w == 1) {
                        auto *ld = ir.CreateLoad(i8, addr);
                        res = (ins.flags & 1u) ? ir.CreateSExt(ld, i64) : ir.CreateZExt(ld, i64);
                    } else if (w == 2) {
                        auto *ld = ir.CreateLoad(ir.getInt16Ty(), addr);
                        ld->setAlignment(llvm::Align(1));
                        res = (ins.flags & 1u) ? ir.CreateSExt(ld, i64) : ir.CreateZExt(ld, i64);
                    } else if (w == 4) {
                        auto *ld = ir.CreateLoad(i32, addr);
                        ld->setAlignment(llvm::Align(1));
                        res = (ins.flags & 1u) ? ir.CreateSExt(ld, i64) : ir.CreateZExt(ld, i64);
                    } else {
                        auto *ld = ir.CreateLoad(i64, addr);
                        ld->setAlignment(llvm::Align(1));
                        res = ld;
                    }
                    write_int_raw(ins.r0, res, ins.pc, true);
                    break;
                }
                case AUTO_OP_BGET_CONST: {
                    auto *off = read_int(ins.r1, ins.pc);
                    auto *bl = ir.getInt64(ins.str_len);
                    auto *bp = lit_bytes_ptr(ins);
                    const uint32_t w = ins.subop;
                    auto *in_rng = ir.CreateAnd(
                        ir.CreateICmpSGE(off, ir.getInt64(0)),
                        ir.CreateAnd(ir.CreateICmpUGE(bl, ir.getInt64(w)),
                                     ir.CreateICmpULE(off, ir.CreateSub(bl, ir.getInt64(w)))));
                    guard_true(ir.CreateAnd(in_rng, ir.CreateIsNotNull(bp)), ins.pc);
                    auto *addr = ir.CreateGEP(i8, bp, off);
                    llvm::Value *res = nullptr;
                    if (w == 1) {
                        auto *ld = ir.CreateLoad(i8, addr);
                        res = (ins.flags & 1u) ? ir.CreateSExt(ld, i64) : ir.CreateZExt(ld, i64);
                    } else if (w == 2) {
                        auto *ld = ir.CreateLoad(ir.getInt16Ty(), addr);
                        ld->setAlignment(llvm::Align(1));
                        res = (ins.flags & 1u) ? ir.CreateSExt(ld, i64) : ir.CreateZExt(ld, i64);
                    } else if (w == 4) {
                        auto *ld = ir.CreateLoad(i32, addr);
                        ld->setAlignment(llvm::Align(1));
                        res = (ins.flags & 1u) ? ir.CreateSExt(ld, i64) : ir.CreateZExt(ld, i64);
                    } else {
                        auto *ld = ir.CreateLoad(i64, addr);
                        ld->setAlignment(llvm::Align(1));
                        res = ld;
                    }
                    write_int_raw(ins.r0, res, ins.pc, true);
                    break;
                }
                case AUTO_OP_BSET: {
                    emit_global_epoch_bump();
                    auto *dst = read_ptr(ins.r0, ins.pc, true);
                    auto *off = read_int(ins.r1, ins.pc);
                    auto *val = read_int(ins.r2, ins.pc);
                    llvm::Value *bp = nullptr, *bl = nullptr;
                    emit_load_bin_view(dst, bp, bl);
                    const uint32_t w = ins.subop;
                    const bool is_signed = (ins.flags & 1u) != 0u;
                    auto *in_rng = ir.CreateAnd(
                        ir.CreateICmpSGE(off, ir.getInt64(0)),
                        ir.CreateAnd(ir.CreateICmpUGE(bl, ir.getInt64(w)),
                                     ir.CreateICmpULE(off, ir.CreateSub(bl, ir.getInt64(w)))));
                    llvm::Value *val_ok = ir.getTrue();
                    if (w == 1) {
                        val_ok = is_signed
                            ? ir.CreateAnd(ir.CreateICmpSGE(val, ir.getInt64(-128)), ir.CreateICmpSLE(val, ir.getInt64(127)))
                            : ir.CreateICmpULE(val, ir.getInt64(255));
                    } else if (w == 2) {
                        val_ok = is_signed
                            ? ir.CreateAnd(ir.CreateICmpSGE(val, ir.getInt64(-32768)), ir.CreateICmpSLE(val, ir.getInt64(32767)))
                            : ir.CreateICmpULE(val, ir.getInt64(65535));
                    } else if (w == 4) {
                        val_ok = is_signed
                            ? ir.CreateAnd(ir.CreateICmpSGE(val, ir.getInt64(-2147483648LL)), ir.CreateICmpSLE(val, ir.getInt64(2147483647LL)))
                            : ir.CreateICmpULE(val, ir.getInt64(4294967295ULL));
                    }
                    guard_true(ir.CreateAnd(ir.CreateAnd(in_rng, val_ok),
                                            ir.CreateIsNotNull(bp)), ins.pc);
                    bp = ensure_binary_cow_writable(dst, bp, ins.pc);
                    auto *addr = ir.CreateGEP(i8, bp, off);
                    if (w == 1) {
                        ir.CreateStore(ir.CreateTrunc(val, i8), addr);
                    } else if (w == 2) {
                        auto *st = ir.CreateStore(ir.CreateTrunc(val, ir.getInt16Ty()), addr);
                        st->setAlignment(llvm::Align(1));
                    } else if (w == 4) {
                        auto *st = ir.CreateStore(ir.CreateTrunc(val, i32), addr);
                        st->setAlignment(llvm::Align(1));
                    } else {
                        auto *st = ir.CreateStore(val, addr);
                        st->setAlignment(llvm::Align(1));
                    }
                    if (lay.flag_private_mask) {
                        auto *st_fl = ir.CreateLoad(i32, byte_gep(dst, lay.status_offset));
                        ir.CreateStore(ir.CreateAnd(st_fl, ir.getInt32(~lay.flag_private_mask)),
                                       byte_gep(dst, lay.status_offset));
                    }
                    break;
                }
                case AUTO_OP_PGETI: {
                    auto *src = read_ptr(ins.r1, ins.pc, true);
                    auto *idx = read_int(ins.r2, ins.pc);
                    llvm::Value *bp = nullptr, *bl = nullptr;
                    emit_load_bin_view(src, bp, bl);
                    auto *in_rng = ir.CreateAnd(ir.CreateICmpSGE(idx, ir.getInt64(0)),
                                                ir.CreateICmpULT(idx, ir.CreateLShr(bl, 3)));
                    guard_true(ir.CreateAnd(in_rng, ir.CreateIsNotNull(bp)), ins.pc);
                    auto *addr = ir.CreateGEP(i8, bp, ir.CreateShl(idx, 3));
                    auto *ld = ir.CreateLoad(i64, addr);
                    ld->setAlignment(llvm::Align(1));
                    write_int_raw(ins.r0, ld, ins.pc, true);
                    break;
                }
                case AUTO_OP_PSETI: {
                    emit_global_epoch_bump();
                    auto *dst = read_ptr(ins.r0, ins.pc, true);
                    auto *idx = read_int(ins.r1, ins.pc);
                    auto *val = read_int(ins.r2, ins.pc);
                    llvm::Value *bp = nullptr, *bl = nullptr;
                    emit_load_bin_view(dst, bp, bl);
                    auto *in_rng = ir.CreateAnd(ir.CreateICmpSGE(idx, ir.getInt64(0)),
                                                ir.CreateICmpULT(idx, ir.CreateLShr(bl, 3)));
                    guard_true(ir.CreateAnd(in_rng, ir.CreateIsNotNull(bp)), ins.pc);
                    bp = ensure_binary_cow_writable(dst, bp, ins.pc);
                    auto *addr = ir.CreateGEP(i8, bp, ir.CreateShl(idx, 3));
                    auto *st = ir.CreateStore(val, addr);
                    st->setAlignment(llvm::Align(1));
                    break;
                }
                case AUTO_OP_PGETF: {
                    auto *src = read_ptr(ins.r1, ins.pc, true);
                    auto *idx = read_int(ins.r2, ins.pc);
                    llvm::Value *bp = nullptr, *bl = nullptr;
                    emit_load_bin_view(src, bp, bl);
                    auto *in_rng = ir.CreateAnd(ir.CreateICmpSGE(idx, ir.getInt64(0)),
                                                ir.CreateICmpULT(idx, ir.CreateLShr(bl, 3)));
                    guard_true(ir.CreateAnd(in_rng, ir.CreateIsNotNull(bp)), ins.pc);
                    auto *addr = ir.CreateGEP(i8, bp, ir.CreateShl(idx, 3));
                    auto *ld = ir.CreateLoad(f64, addr);
                    ld->setAlignment(llvm::Align(1));
                    write_float_raw(ins.r0, ld, ins.pc, true);
                    break;
                }
                case AUTO_OP_PSETF: {
                    emit_global_epoch_bump();
                    auto *dst = read_ptr(ins.r0, ins.pc, true);
                    auto *idx = read_int(ins.r1, ins.pc);
                    auto *val = read_float(ins.r2, ins.pc);
                    llvm::Value *bp = nullptr, *bl = nullptr;
                    emit_load_bin_view(dst, bp, bl);
                    auto *in_rng = ir.CreateAnd(ir.CreateICmpSGE(idx, ir.getInt64(0)),
                                                ir.CreateICmpULT(idx, ir.CreateLShr(bl, 3)));
                    guard_true(ir.CreateAnd(in_rng, ir.CreateIsNotNull(bp)), ins.pc);
                    bp = ensure_binary_cow_writable(dst, bp, ins.pc);
                    auto *addr = ir.CreateGEP(i8, bp, ir.CreateShl(idx, 3));
                    auto *st = ir.CreateStore(val, addr);
                    st->setAlignment(llvm::Align(1));
                    break;
                }
                case AUTO_OP_BGETF: {
                    auto *src = read_ptr(ins.r1, ins.pc, true);
                    auto *off = read_int(ins.r2, ins.pc);
                    llvm::Value *bp = nullptr, *bl = nullptr;
                    emit_load_bin_view(src, bp, bl);
                    const uint32_t w = ins.subop;
                    auto *in_rng = ir.CreateAnd(
                        ir.CreateICmpSGE(off, ir.getInt64(0)),
                        ir.CreateAnd(ir.CreateICmpUGE(bl, ir.getInt64(w)),
                                     ir.CreateICmpULE(off, ir.CreateSub(bl, ir.getInt64(w)))));
                    guard_true(ir.CreateAnd(in_rng, ir.CreateIsNotNull(bp)), ins.pc);
                    auto *addr = ir.CreateGEP(i8, bp, off);
                    llvm::Value *res = nullptr;
                    if (w == 4) {
                        auto *ld = ir.CreateLoad(ir.getFloatTy(), addr);
                        ld->setAlignment(llvm::Align(1));
                        res = ir.CreateFPExt(ld, f64);
                    } else {
                        auto *ld = ir.CreateLoad(f64, addr);
                        ld->setAlignment(llvm::Align(1));
                        res = ld;
                    }
                    write_float_raw(ins.r0, res, ins.pc, true);
                    break;
                }
                case AUTO_OP_BGETF_CONST: {
                    auto *off = read_int(ins.r1, ins.pc);
                    auto *bl = ir.getInt64(ins.str_len);
                    auto *bp = lit_bytes_ptr(ins);
                    const uint32_t w = ins.subop;
                    auto *in_rng = ir.CreateAnd(
                        ir.CreateICmpSGE(off, ir.getInt64(0)),
                        ir.CreateAnd(ir.CreateICmpUGE(bl, ir.getInt64(w)),
                                     ir.CreateICmpULE(off, ir.CreateSub(bl, ir.getInt64(w)))));
                    guard_true(ir.CreateAnd(in_rng, ir.CreateIsNotNull(bp)), ins.pc);
                    auto *addr = ir.CreateGEP(i8, bp, off);
                    llvm::Value *res = nullptr;
                    if (w == 4) {
                        auto *ld = ir.CreateLoad(ir.getFloatTy(), addr);
                        ld->setAlignment(llvm::Align(1));
                        res = ir.CreateFPExt(ld, f64);
                    } else {
                        auto *ld = ir.CreateLoad(f64, addr);
                        ld->setAlignment(llvm::Align(1));
                        res = ld;
                    }
                    write_float_raw(ins.r0, res, ins.pc, true);
                    break;
                }
                case AUTO_OP_BSETF: {
                    emit_global_epoch_bump();
                    auto *dst = read_ptr(ins.r0, ins.pc, true);
                    auto *off = read_int(ins.r1, ins.pc);
                    auto *val = read_float(ins.r2, ins.pc);
                    llvm::Value *bp = nullptr, *bl = nullptr;
                    emit_load_bin_view(dst, bp, bl);
                    const uint32_t w = ins.subop;
                    auto *in_rng = ir.CreateAnd(
                        ir.CreateICmpSGE(off, ir.getInt64(0)),
                        ir.CreateAnd(ir.CreateICmpUGE(bl, ir.getInt64(w)),
                                     ir.CreateICmpULE(off, ir.CreateSub(bl, ir.getInt64(w)))));
                    guard_true(ir.CreateAnd(in_rng, ir.CreateIsNotNull(bp)), ins.pc);
                    bp = ensure_binary_cow_writable(dst, bp, ins.pc);
                    auto *addr = ir.CreateGEP(i8, bp, off);
                    if (w == 4) {
                        auto *st = ir.CreateStore(ir.CreateFPTrunc(val, ir.getFloatTy()), addr);
                        st->setAlignment(llvm::Align(1));
                    } else {
                        auto *st = ir.CreateStore(val, addr);
                        st->setAlignment(llvm::Align(1));
                    }
                    if (lay.flag_private_mask) {
                        auto *st_fl = ir.CreateLoad(i32, byte_gep(dst, lay.status_offset));
                        ir.CreateStore(ir.CreateAnd(st_fl, ir.getInt32(~lay.flag_private_mask)),
                                       byte_gep(dst, lay.status_offset));
                    }
                    break;
                }
                case AUTO_OP_DCOPY: {
                    emit_slot_write_epoch(ins.r0);
                    auto *dst = read_ptr(ins.r0, ins.pc, true);
                    auto *src = read_ptr(ins.r1, ins.pc, true);
                    auto *done_bb = add_bb("dcopy.done");
                    auto *chk_bb = add_bb("dcopy.chk");
                    auto *fast_bb = add_bb("dcopy.fast");
                    auto *slow_bb = add_bb("dcopy.slow");
                    ir.CreateCondBr(ir.CreateICmpEQ(dst, src), done_bb, chk_bb);

                    ir.SetInsertPoint(chk_bb);
                    llvm::Value *fl_src = nullptr;
                    auto *src_fast = emit_is_fast_dec(src, fl_src);
                    auto *dst_clean = emit_v_clean_for_fast_dec(dst);
                    ir.CreateCondBr(ir.CreateAnd(src_fast, dst_clean), fast_bb, slow_bb, hot_branch);

                    ir.SetInsertPoint(fast_bb);
                    auto *dst_fl = ir.CreateLoad(i8, byte_gep(dst, lay.val_flags_offset));
                    auto *keep = ir.CreateAnd(dst_fl, ir.getInt8(kValFlagPersistent));
                    auto *copy_fl = ir.CreateOr(
                        keep, ir.CreateAnd(fl_src, ir.getInt8(static_cast<int8_t>(~kValFlagPersistent))));
                    ir.CreateStore(ir.getInt8(kKindDecFast), byte_gep(dst, lay.kind_offset));
                    ir.CreateStore(copy_fl, byte_gep(dst, lay.val_flags_offset));
                    ir.CreateStore(ir.CreateLoad(i16, byte_gep(src, lay.dec_fast_exp_offset)),
                                   byte_gep(dst, lay.dec_fast_exp_offset));
                    ir.CreateStore(ir.CreateLoad(i64, byte_gep(src, lay.dec_fast_coeff_offset)),
                                   byte_gep(dst, lay.dec_fast_coeff_offset));
                    ir.CreateBr(done_bb);

                    ir.SetInsertPoint(slow_bb);
                    auto *dc_ty = llvm::FunctionType::get(ir.getVoidTy(), {ptr, ptr, ptr}, false);
                    ir.CreateCall(ext_cb("rxvm_auto_cb_dcopy_reg", dc_ty), {rt_arg, dst, src});
                    ir.CreateBr(done_bb);

                    ir.SetInsertPoint(done_bb);
                    open = true;
                    break;
                }
                case AUTO_OP_DEC_UNARY: {
                    emit_slot_write_epoch(ins.r0);
                    auto *v0 = read_ptr(ins.r0, ins.pc, true);
                    const auto dsub = static_cast<rxvm_auto_dec_subop>(ins.subop);
                    llvm::Value *mc_ok = is_mc_bool ? is_mc_bool : ir.getFalse();

                    if (dsub == AUTO_DEC_LOAD_LIT && (ins.flags & 2u) != 0u) {
                        int16_t lit_exp = static_cast<int16_t>(ins.target0 & 0xffffu);
                        uint8_t lit_dig = static_cast<uint8_t>((ins.target0 >> 16) & 0xffu);
                        uint8_t lit_fl = static_cast<uint8_t>((ins.target0 >> 24) & 0xffu);
                        uint64_t lit_c = static_cast<uint64_t>(ins.imm);

                        auto *nlo = ir.CreateLoad(i64, cur_num_lo);
                        auto *cur_dig = ir.CreateTrunc(nlo, i32);
                        auto *fast_ok = ir.CreateAnd(
                            ir.CreateAnd(mc_ok, ir.CreateICmpSGE(cur_dig, ir.getInt32(lit_dig))),
                            emit_v_whole_clean_for_fast_dec(v0));

                        auto *fast_bb = add_bb("dlit.fast");
                        auto *slow_bb = add_bb("dlit.slow");
                        auto *done_bb = add_bb("dlit.done");
                        ir.CreateCondBr(fast_ok, fast_bb, slow_bb, hot_branch);

                        ir.SetInsertPoint(fast_bb);
                        auto *lit_neg = ((lit_fl & 0x80u) != 0u) ? ir.getTrue() : ir.getFalse();
                        emit_store_fast_dec(v0, ir.getInt16(lit_exp), ir.getInt8(lit_dig),
                                            lit_neg, ir.getInt64(lit_c), true);
                        ir.CreateBr(done_bb);

                        ir.SetInsertPoint(slow_bb);
                        flush_num_ctx();
                        auto *du_ty = llvm::FunctionType::get(i32, {ptr, i32, ptr, ptr}, false);
                        auto *rc = ir.CreateCall(ext_cb("rxvm_auto_cb_dec_unary", du_ty),
                            {rt_arg, ir.getInt32(ins.aux), v0, lit_bytes_ptr(ins)});
                        guard_true(ir.CreateICmpSGE(rc, ir.getInt32(0)), ins.pc);
                        ir.CreateBr(done_bb);

                        ir.SetInsertPoint(done_bb);
                        open = true;
                        break;
                    }

                    if (dsub == AUTO_DEC_ITOD || dsub == AUTO_DEC_BTOD) {
                        auto *iv = emit_load_cell_int(v0);
                        auto *fast_bb = add_bb("itod.fast");
                        auto *slow_bb = add_bb("itod.slow");
                        auto *done_bb = add_bb("itod.done");
                        if (dsub == AUTO_DEC_BTOD) {
                            auto *fast_ok = ir.CreateAnd(mc_ok, emit_v_clean_for_fast_dec(v0));
                            ir.CreateCondBr(fast_ok, fast_bb, slow_bb, hot_branch);
                            ir.SetInsertPoint(fast_bb);
                            auto *bv = ir.CreateZExt(ir.CreateICmpNE(iv, ir.getInt64(0)), i64);
                            emit_store_fast_dec(v0, ir.getInt16(0), ir.getInt8(1), ir.getFalse(), bv, false);
                            ir.CreateBr(done_bb);
                        } else {
                            auto *is_neg = ir.CreateICmpSLT(iv, ir.getInt64(0));
                            auto *mag = ir.CreateSelect(is_neg, ir.CreateSub(ir.getInt64(0), iv), iv);
                            auto *in_rng = ir.CreateICmpULE(mag, ir.getInt64(999999999999999999ULL));
                            auto *fast_ok = ir.CreateAnd(ir.CreateAnd(mc_ok, in_rng),
                                                         emit_v_clean_for_fast_dec(v0));
                            ir.CreateCondBr(fast_ok, fast_bb, slow_bb, hot_branch);
                            ir.SetInsertPoint(fast_bb);
                            auto *dig8 = ir.CreateTrunc(emit_count_digits_u64(mag), i8);
                            emit_store_fast_dec(v0, ir.getInt16(0), dig8, is_neg, mag, false);
                            ir.CreateBr(done_bb);
                        }
                        ir.SetInsertPoint(slow_bb);
                        flush_num_ctx();
                        auto *du_ty = llvm::FunctionType::get(i32, {ptr, i32, ptr, ptr}, false);
                        auto *rc = ir.CreateCall(ext_cb("rxvm_auto_cb_dec_unary", du_ty),
                            {rt_arg, ir.getInt32(ins.aux), v0, llvm::ConstantPointerNull::get(ptr)});
                        guard_true(ir.CreateICmpSGE(rc, ir.getInt32(0)), ins.pc);
                        ir.CreateBr(done_bb);

                        ir.SetInsertPoint(done_bb);
                        open = true;
                        break;
                    }

                    if (dsub == AUTO_DEC_DTOI || dsub == AUTO_DEC_DTOB) {
                        llvm::Value *fl = nullptr;
                        auto *is_act = emit_is_fast_dec(v0, fl);
                        auto *coeff = ir.CreateLoad(i64, byte_gep(v0, lay.dec_fast_coeff_offset));
                        llvm::Value *fast_ok = ir.CreateAnd(mc_ok, is_act);
                        if (dsub == AUTO_DEC_DTOI) {
                            auto *exp16 = ir.CreateLoad(i16, byte_gep(v0, lay.dec_fast_exp_offset));
                            auto *exp_ok = ir.CreateOr(ir.CreateICmpEQ(exp16, ir.getInt16(0)),
                                                       ir.CreateICmpEQ(coeff, ir.getInt64(0)));
                            fast_ok = ir.CreateAnd(fast_ok, exp_ok);
                        }

                        auto *fast_bb = add_bb("dtoi.fast");
                        auto *slow_bb = add_bb("dtoi.slow");
                        auto *done_bb = add_bb("dtoi.done");
                        ir.CreateCondBr(fast_ok, fast_bb, slow_bb, hot_branch);

                        ir.SetInsertPoint(fast_bb);
                        if (dsub == AUTO_DEC_DTOB) {
                            auto *bv = ir.CreateZExt(ir.CreateICmpNE(coeff, ir.getInt64(0)), i64);
                            emit_store_int_over_clean_or_fast_dec(v0, bv);
                        } else {
                            auto *is_neg = ir.CreateICmpNE(
                                ir.CreateAnd(fl, ir.getInt8(static_cast<int8_t>(0x80))), ir.getInt8(0));
                            auto *ival = ir.CreateSelect(is_neg, ir.CreateSub(ir.getInt64(0), coeff), coeff);
                            emit_store_int_over_clean_or_fast_dec(v0, ival);
                        }
                        ir.CreateBr(done_bb);

                        ir.SetInsertPoint(slow_bb);
                        flush_num_ctx();
                        auto *du_ty = llvm::FunctionType::get(i32, {ptr, i32, ptr, ptr}, false);
                        auto *rc = ir.CreateCall(ext_cb("rxvm_auto_cb_dec_unary", du_ty),
                            {rt_arg, ir.getInt32(ins.aux), v0, llvm::ConstantPointerNull::get(ptr)});
                        guard_true(ir.CreateICmpSGE(rc, ir.getInt32(0)), ins.pc);
                        ir.CreateBr(done_bb);

                        ir.SetInsertPoint(done_bb);
                        open = true;
                        break;
                    }

                    flush_num_ctx();
                    llvm::Value *lit = (ins.flags & 1u)
                        ? lit_bytes_ptr(ins)
                        : static_cast<llvm::Value *>(llvm::ConstantPointerNull::get(ptr));
                    auto *du_ty = llvm::FunctionType::get(i32, {ptr, i32, ptr, ptr}, false);
                    auto *rc = ir.CreateCall(ext_cb("rxvm_auto_cb_dec_unary", du_ty),
                        {rt_arg, ir.getInt32(ins.aux), v0, lit});
                    guard_true(ir.CreateICmpSGE(rc, ir.getInt32(0)), ins.pc);
                    break;
                }
                case AUTO_OP_DEC_RRR: {
                    const bool out_unboxed = ((ins.flags & 4u) != 0u) && is_unboxed(ins.r0);
                    if (!out_unboxed) emit_slot_write_epoch(ins.r0);
                    if (ins.flags & 64u) emit_slot_write_epoch(ins.r1);
                    llvm::Value *v0 = out_unboxed
                        ? static_cast<llvm::Value *>(llvm::ConstantPointerNull::get(ptr))
                        : read_ptr(ins.r0, ins.pc, true);
                    auto *v1 = read_ptr(ins.r1, ins.pc, true);
                    auto *v2 = read_ptr(ins.r2, ins.pc, true);
                    const auto dsub = static_cast<rxvm_auto_dec_subop>(ins.subop);
                    llvm::Value *mc_ok = is_mc_bool ? is_mc_bool : ir.getFalse();

                    if (dsub >= AUTO_DEC_EQ && dsub <= AUTO_DEC_LTE) {
                        llvm::Value *fl1 = nullptr, *fl2 = nullptr;
                        auto *f1_ok = emit_is_fast_dec(v1, fl1);
                        auto *f2_ok = emit_is_fast_dec(v2, fl2);
                        auto *nlo = ir.CreateLoad(i64, cur_num_lo);
                        auto *fuzz_z = ir.CreateICmpEQ(
                            ir.CreateTrunc(ir.CreateLShr(nlo, 32), i32), ir.getInt32(0));
                        auto *both_fast = ir.CreateAnd(f1_ok, f2_ok);
                        llvm::Value *fast_ok = ir.CreateAnd(mc_ok, ir.CreateAnd(fuzz_z, both_fast));
                        if (!out_unboxed) {
                            fast_ok = ir.CreateAnd(fast_ok, emit_v_clean_for_fast_dec(v0));
                        }

                        auto *fast_bb = add_bb("dcmp.fast");
                        auto *slow_bb = add_bb("dcmp.slow");
                        auto *done_bb = add_bb("dcmp.end");
                        ir.CreateCondBr(fast_ok, fast_bb, slow_bb, hot_branch);

                        ir.SetInsertPoint(fast_bb);
                        llvm::Value *c1, *e1, *d1, *neg1, *c2, *e2, *d2, *neg2;
                        emit_load_fast_dec(v1, fl1, c1, e1, d1, neg1);
                        emit_load_fast_dec(v2, fl2, c2, e2, d2, neg2);
                        auto *cmp_b = emit_fast_dec_cmp_operands(
                            ins.subop, c1, e1, d1, neg1, c2, e2, d2, neg2);
                        auto *cmp64 = ir.CreateZExt(cmp_b, i64);
                        if (out_unboxed) {
                            if (ins.r0 < unboxed_vars.size() && unboxed_vars[ins.r0])
                                ir.CreateStore(cmp64, unboxed_vars[ins.r0]);
                        } else {
                            emit_store_int_over_clean_or_fast_dec(v0, cmp64);
                        }
                        ir.CreateBr(done_bb);

                        ir.SetInsertPoint(slow_bb);
                        flush_num_ctx();
                        uint32_t packed = ins.aux | (static_cast<uint32_t>(out_unboxed ? 4u : 0u) << 24);
                        auto *dr_ty = llvm::FunctionType::get(i32, {ptr, i32, i32, i32, ptr, ptr, ptr}, false);
                        auto *rc = ir.CreateCall(ext_cb("rxvm_auto_cb_dec_rrr", dr_ty),
                            {rt_arg, ir.getInt32(desc.proc_id), ir.getInt32(ins.pc), ir.getInt32(packed),
                             v0, v1, v2});
                        guard_true(ir.CreateICmpSGE(rc, ir.getInt32(0)), ins.pc);
                        if (out_unboxed && ins.r0 < unboxed_vars.size() && unboxed_vars[ins.r0]) {
                            ir.CreateStore(ir.CreateZExt(rc, i64), unboxed_vars[ins.r0]);
                        }
                        ir.CreateBr(done_bb);

                        ir.SetInsertPoint(done_bb);
                        open = true;
                        break;
                    }

                    if (!out_unboxed && (dsub == AUTO_DEC_ADD || dsub == AUTO_DEC_SUB || dsub == AUTO_DEC_MUL)) {
                        llvm::Value *fl1 = nullptr, *fl2 = nullptr;
                        auto *f1_ok = emit_is_fast_dec(v1, fl1);
                        auto *f2_ok = emit_is_fast_dec(v2, fl2);
                        auto *both_fast = ir.CreateAnd(mc_ok, ir.CreateAnd(f1_ok, f2_ok));
                        llvm::Value *c1, *e1, *d1, *s1, *c2, *e2, *d2, *s2;
                        emit_load_fast_dec(v1, fl1, c1, e1, d1, s1);
                        emit_load_fast_dec(v2, fl2, c2, e2, d2, s2);

                        auto *slow_bb = add_bb("drrr.slow");
                        auto *done_bb = add_bb("drrr.done");
                        if (dsub == AUTO_DEC_MUL) {
                            emit_try_inline_mul(v0, c1, e1, d1, s1, c2, e2, d2, s2, both_fast, slow_bb, done_bb);
                        } else {
                            emit_try_inline_addsub(ins.subop, v0, c1, e1, d1, s1, c2, e2, d2, s2, both_fast, slow_bb, done_bb);
                        }

                        ir.SetInsertPoint(slow_bb);
                        flush_num_ctx();
                        uint32_t packed = ins.aux;
                        auto *dr_ty = llvm::FunctionType::get(i32, {ptr, i32, i32, i32, ptr, ptr, ptr}, false);
                        auto *rc = ir.CreateCall(ext_cb("rxvm_auto_cb_dec_rrr", dr_ty),
                            {rt_arg, ir.getInt32(desc.proc_id), ir.getInt32(ins.pc), ir.getInt32(packed),
                             v0, v1, v2});
                        guard_true(ir.CreateICmpSGE(rc, ir.getInt32(0)), ins.pc);
                        ir.CreateBr(done_bb);

                        ir.SetInsertPoint(done_bb);
                        open = true;
                        break;
                    }

                    flush_num_ctx();
                    uint32_t packed = ins.aux | (static_cast<uint32_t>(out_unboxed ? 4u : 0u) << 24);
                    auto *dr_ty = llvm::FunctionType::get(i32, {ptr, i32, i32, i32, ptr, ptr, ptr}, false);
                    auto *rc = ir.CreateCall(ext_cb("rxvm_auto_cb_dec_rrr", dr_ty),
                        {rt_arg, ir.getInt32(desc.proc_id), ir.getInt32(ins.pc), ir.getInt32(packed),
                         v0, v1, v2});
                    guard_true(ir.CreateICmpSGE(rc, ir.getInt32(0)), ins.pc);
                    if (out_unboxed && ins.r0 < unboxed_vars.size() && unboxed_vars[ins.r0]) {
                        ir.CreateStore(ir.CreateZExt(rc, i64), unboxed_vars[ins.r0]);
                    }
                    break;
                }
                case AUTO_OP_DEC_LIT: {
                    const bool out_unboxed = ((ins.flags & 4u) != 0u) && is_unboxed(ins.r0);
                    if (!out_unboxed) emit_slot_write_epoch(ins.r0);
                    llvm::Value *v0 = out_unboxed
                        ? static_cast<llvm::Value *>(llvm::ConstantPointerNull::get(ptr))
                        : read_ptr(ins.r0, ins.pc, true);
                    auto *v1 = read_ptr(ins.r1, ins.pc, true);
                    const auto dsub = static_cast<rxvm_auto_dec_subop>(ins.subop);
                    const bool has_prelit = (ins.flags & 2u) != 0u;
                    const bool lit_on_lhs = (ins.flags & 16u) != 0u;
                    llvm::Value *mc_ok = is_mc_bool ? is_mc_bool : ir.getFalse();

                    if (has_prelit && dsub >= AUTO_DEC_EQ && dsub <= AUTO_DEC_LTE) {
                        int16_t lit_exp = static_cast<int16_t>(ins.target0 & 0xffffu);
                        uint8_t lit_dig = static_cast<uint8_t>((ins.target0 >> 16) & 0xffu);
                        uint8_t lit_fl = static_cast<uint8_t>((ins.target0 >> 24) & 0xffu);
                        uint64_t lit_c = static_cast<uint64_t>(ins.imm);

                        llvm::Value *fl_r = nullptr;
                        auto *r_fast = emit_is_fast_dec(v1, fl_r);
                        auto *nlo = ir.CreateLoad(i64, cur_num_lo);
                        auto *cur_dig = ir.CreateTrunc(nlo, i32);
                        auto *fuzz_z = ir.CreateICmpEQ(
                            ir.CreateTrunc(ir.CreateLShr(nlo, 32), i32), ir.getInt32(0));
                        auto *lit_ok = ir.CreateAnd(mc_ok, ir.CreateICmpSGE(cur_dig, ir.getInt32(lit_dig)));
                        llvm::Value *fast_ok = ir.CreateAnd(fuzz_z, ir.CreateAnd(r_fast, lit_ok));
                        if (!out_unboxed) {
                            fast_ok = ir.CreateAnd(fast_ok, emit_v_clean_for_fast_dec(v0));
                        }

                        auto *fast_bb = add_bb("dcmpl.fast");
                        auto *slow_bb = add_bb("dcmpl.slow");
                        auto *done_bb = add_bb("dcmpl.end");
                        ir.CreateCondBr(fast_ok, fast_bb, slow_bb, hot_branch);

                        ir.SetInsertPoint(fast_bb);
                        llvm::Value *c_r, *e_r, *d_r, *neg_r;
                        emit_load_fast_dec(v1, fl_r, c_r, e_r, d_r, neg_r);
                        auto *c_l = ir.getInt64(lit_c);
                        auto *e_l = ir.getInt32(static_cast<int32_t>(lit_exp));
                        auto *d_l = ir.getInt32(static_cast<int32_t>(lit_dig));
                        auto *neg_l = ((lit_fl & 0x80u) != 0u) ? ir.getTrue() : ir.getFalse();
                        auto *cmp_b = lit_on_lhs
                            ? emit_fast_dec_cmp_operands(ins.subop, c_l, e_l, d_l, neg_l, c_r, e_r, d_r, neg_r)
                            : emit_fast_dec_cmp_operands(ins.subop, c_r, e_r, d_r, neg_r, c_l, e_l, d_l, neg_l);
                        auto *cmp64 = ir.CreateZExt(cmp_b, i64);
                        if (out_unboxed) {
                            if (ins.r0 < unboxed_vars.size() && unboxed_vars[ins.r0])
                                ir.CreateStore(cmp64, unboxed_vars[ins.r0]);
                        } else {
                            emit_store_int_over_clean_or_fast_dec(v0, cmp64);
                        }
                        ir.CreateBr(done_bb);

                        ir.SetInsertPoint(slow_bb);
                        flush_num_ctx();
                        auto *lit = lit_bytes_ptr(ins);
                        uint32_t packed = ins.aux | (static_cast<uint32_t>(out_unboxed ? 4u : 0u) << 24);
                        auto *dl_ty = llvm::FunctionType::get(i32, {ptr, i32, i32, i32, ptr, ptr, ptr}, false);
                        auto *rc = ir.CreateCall(ext_cb("rxvm_auto_cb_dec_lit", dl_ty),
                            {rt_arg, ir.getInt32(desc.proc_id), ir.getInt32(ins.pc), ir.getInt32(packed),
                             v0, v1, lit});
                        guard_true(ir.CreateICmpSGE(rc, ir.getInt32(0)), ins.pc);
                        if (out_unboxed && ins.r0 < unboxed_vars.size() && unboxed_vars[ins.r0]) {
                            ir.CreateStore(ir.CreateZExt(rc, i64), unboxed_vars[ins.r0]);
                        }
                        ir.CreateBr(done_bb);

                        ir.SetInsertPoint(done_bb);
                        open = true;
                        break;
                    }

                    if (has_prelit && !out_unboxed &&
                        (dsub == AUTO_DEC_ADD || dsub == AUTO_DEC_SUB || dsub == AUTO_DEC_MUL)) {
                        int16_t lit_exp = static_cast<int16_t>(ins.target0 & 0xffffu);
                        uint8_t lit_dig = static_cast<uint8_t>((ins.target0 >> 16) & 0xffu);
                        uint8_t lit_fl = static_cast<uint8_t>((ins.target0 >> 24) & 0xffu);
                        uint64_t lit_c = static_cast<uint64_t>(ins.imm);

                        llvm::Value *fl_r = nullptr;
                        auto *r_fast = emit_is_fast_dec(v1, fl_r);
                        auto *nlo = ir.CreateLoad(i64, cur_num_lo);
                        auto *cur_dig = ir.CreateTrunc(nlo, i32);
                        auto *extra_ok = ir.CreateAnd(r_fast, ir.CreateAnd(
                            mc_ok, ir.CreateICmpSGE(cur_dig, ir.getInt32(lit_dig))));

                        llvm::Value *c_r, *e_r, *d_r, *s_r;
                        emit_load_fast_dec(v1, fl_r, c_r, e_r, d_r, s_r);
                        auto *c_l = ir.getInt64(lit_c);
                        auto *e_l = ir.getInt32(static_cast<int32_t>(lit_exp));
                        auto *d_l = ir.getInt32(static_cast<int32_t>(lit_dig));
                        auto *s_l = ((lit_fl & 0x80u) != 0u) ? ir.getTrue() : ir.getFalse();

                        auto *slow_bb = add_bb("dlit.op.slow");
                        auto *done_bb = add_bb("dlit.op.done");
                        if (dsub == AUTO_DEC_MUL) {
                            emit_try_inline_mul(v0, c_r, e_r, d_r, s_r, c_l, e_l, d_l, s_l, extra_ok, slow_bb, done_bb);
                        } else if (lit_on_lhs) {
                            emit_try_inline_addsub(ins.subop, v0, c_l, e_l, d_l, s_l, c_r, e_r, d_r, s_r, extra_ok, slow_bb, done_bb);
                        } else {
                            emit_try_inline_addsub(ins.subop, v0, c_r, e_r, d_r, s_r, c_l, e_l, d_l, s_l, extra_ok, slow_bb, done_bb);
                        }

                        ir.SetInsertPoint(slow_bb);
                        flush_num_ctx();
                        auto *lit = lit_bytes_ptr(ins);
                        uint32_t packed = ins.aux;
                        auto *dl_ty = llvm::FunctionType::get(i32, {ptr, i32, i32, i32, ptr, ptr, ptr}, false);
                        auto *rc = ir.CreateCall(ext_cb("rxvm_auto_cb_dec_lit", dl_ty),
                            {rt_arg, ir.getInt32(desc.proc_id), ir.getInt32(ins.pc), ir.getInt32(packed),
                             v0, v1, lit});
                        guard_true(ir.CreateICmpSGE(rc, ir.getInt32(0)), ins.pc);
                        ir.CreateBr(done_bb);

                        ir.SetInsertPoint(done_bb);
                        open = true;
                        break;
                    }

                    flush_num_ctx();
                    auto *lit = lit_bytes_ptr(ins);
                    uint32_t packed = ins.aux | (static_cast<uint32_t>(out_unboxed ? 4u : 0u) << 24);
                    auto *dl_ty = llvm::FunctionType::get(i32, {ptr, i32, i32, i32, ptr, ptr, ptr}, false);
                    auto *rc = ir.CreateCall(ext_cb("rxvm_auto_cb_dec_lit", dl_ty),
                        {rt_arg, ir.getInt32(desc.proc_id), ir.getInt32(ins.pc), ir.getInt32(packed),
                         v0, v1, lit});
                    guard_true(ir.CreateICmpSGE(rc, ir.getInt32(0)), ins.pc);
                    if (out_unboxed && ins.r0 < unboxed_vars.size() && unboxed_vars[ins.r0]) {
                        ir.CreateStore(ir.CreateZExt(rc, i64), unboxed_vars[ins.r0]);
                    }
                    break;
                }
                case AUTO_OP_CALL_NATIVE: {
                    auto *nil = llvm::ConstantPointerNull::get(ptr);
                    llvm::Value *argv = nil;
                    llvm::Value *argc = nullptr;
                    const bool fixed = ins.subop == AUTO_CALL_FIXED;
                    if (fixed) {
                        const uint32_t regs[] = {ins.r1, ins.r2, ins.r3, ins.target0};
                        argc = ir.getInt32(ins.flags);
                        if (ins.flags) argv = fixed_argv;
                        for (uint32_t k = 0; k < ins.flags; ++k) {
                            ir.CreateStore(read_ptr(regs[k], ins.pc),
                                           ir.CreateConstInBoundsGEP1_64(ptr, argv, k));
                        }
                    } else {
                        auto *count = read_int(ins.r1, ins.pc);
                        uint32_t base = ins.r1 + 1u;
                        /* Unsigned comparison also rejects negative counts. */
                        guard_true(ir.CreateICmpULE(count, ir.getInt64(n_slots - base)), ins.pc);
                        argc = ir.CreateTrunc(count, i32);
                        if (base < n_slots) argv = slot_ptrs[base];
                    }
                    llvm::Value *result = ins.r0 == UINT32_MAX ? nil : read_ptr(ins.r0, ins.pc);
                    flush_num_ctx();
                    auto *ty = llvm::FunctionType::get(i32,
                        {ptr, i32, i32, i32, i32, ptr, i32, ptr, i32}, false);
                    auto *rc = ir.CreateCall(ext_cb("rxvm_auto_cb_call_native", ty),
                        {rt_arg, ir.getInt32(desc.proc_id), ir.getInt32(raw_pc(ins.pc)),
                         ir.getInt32(ins.target1), ir.getInt32(ins.aux), result, argc, argv,
                         ir.getInt32(fixed && !ins.flags && ins.r0 != UINT32_MAX)});
                    guard_true(ir.CreateICmpEQ(rc, ir.getInt32(RXVM_AUTO_OK)), raw_pc(ins.pc));
                    /* An external interrupt after the provider completed
                     * must resume at NEXT, never execute the call twice. */
                    emit_poll(ins.target1);
                    break;
                }
                case AUTO_OP_CALL_DYNAMIC: {
                    const uint32_t return_pc = static_cast<uint32_t>(ins.target1);
                    auto *fn_val = read_int(ins.r1, ins.pc);
                    const uint32_t count_reg_orig = ins.r2;
                    auto *cnt_v = read_int(count_reg_orig, ins.pc);
                    const uint32_t win_base = count_reg_orig + 1u;
                    const uint32_t max_win = n_slots > win_base
                        ? std::min<uint32_t>(n_slots - win_base, RXVM_AUTO_MAX_ARGS) : 0u;
                    guard_true(ir.CreateAnd(ir.CreateICmpSGE(cnt_v, ir.getInt64(0)),
                                            ir.CreateICmpULE(cnt_v, ir.getInt64(max_win))), ins.pc);
                    llvm::Value *cargs[RXVM_AUTO_MAX_ARGS] = {};
                    for (uint32_t k = 0; k < RXVM_AUTO_MAX_ARGS; ++k)
                        cargs[k] = llvm::ConstantPointerNull::get(ptr);
                    for (uint32_t k = 0; k < max_win; ++k) {
                        if (is_used(win_base + k) && !is_any_unboxed(win_base + k)) {
                            cargs[k] = read_ptr(win_base + k, ins.pc);
                        }
                    }
                    for (uint32_t k = 4; k < max_win; ++k) {
                        ir.CreateStore(cargs[k], byte_gep(rt_arg, rt_off_extra_arg(k)));
                    }
                    flush_num_ctx();
                    const bool res_unboxed = (ins.r0 == UINT32_MAX) || is_any_unboxed(ins.r0);
                    llvm::Value *callee_ret_cell = llvm::ConstantPointerNull::get(ptr);
                    if (ins.r0 != UINT32_MAX && !res_unboxed) {
                        emit_slot_write_epoch(ins.r0);
                        callee_ret_cell = read_ptr(ins.r0, ins.pc, true);
                    }
                    auto *dty = llvm::FunctionType::get(
                        i64, {ptr, i32, i32, i32, i64, ptr, i64, ptr, ptr, ptr, ptr}, false);
                    auto *call_res = ir.CreateCall(ext_cb("rxvm_auto_cb_dcall", dty),
                        {rt_arg, ir.getInt32(desc.proc_id), ir.getInt32(ins.pc),
                         ir.getInt32(return_pc), fn_val, callee_ret_cell, cnt_v,
                         cargs[0], cargs[1], cargs[2], cargs[3]});

                    auto *not_retry_bb = add_bb("dcall.post");
                    auto *retry_bb = add_bb("dcall.retry");
                    ir.CreateCondBr(ir.CreateICmpNE(call_res, ir.getInt64(~uint64_t(0))),
                                    not_retry_bb, retry_bb, hot_branch);
                    ir.SetInsertPoint(retry_bb);
                    branch_deopt(ins.pc);

                    ir.SetInsertPoint(not_retry_bb);
                    open = true;
                    auto *ok_bb = add_bb("dcall.ok");
                    auto *cdeopt_bb = add_bb("dcall.deopt");
                    ir.CreateCondBr(ir.CreateICmpEQ(call_res, ir.getInt64(RXVM_AUTO_OK)),
                                    ok_bb, cdeopt_bb, hot_branch);
                    caller_deopts.push_back({cdeopt_bb, return_pc, win_base, ins.r0});
                    ir.SetInsertPoint(ok_bb);
                    if (ins.r0 != UINT32_MAX && is_unboxed(ins.r0)) {
                        auto *rv = ir.CreateLoad(i64, byte_gep(rt_arg, offsetof(rxvm_auto_runtime_abi, ret_int_out)));
                        ir.CreateStore(rv, unboxed_vars[ins.r0]);
                    } else if (ins.r0 != UINT32_MAX && is_unboxed_f64(ins.r0)) {
                        auto *rfv = ir.CreateLoad(f64, byte_gep(rt_arg, offsetof(rxvm_auto_runtime_abi, ret_float_out)));
                        ir.CreateStore(rfv, unboxed_f64_vars[ins.r0]);
                    }
                    emit_poll(return_pc);
                    break;
                }
                case AUTO_OP_CALL_DIRECT: {
                    const uint32_t callee_id = ins.aux;
                    const uint32_t return_pc = static_cast<uint32_t>(ins.target1);
                    const auto kind = static_cast<rxvm_auto_call_kind>(ins.subop);
                    llvm::Value *call_argc = nullptr;
                    llvm::Value *cargs[RXVM_AUTO_MAX_ARGS] = {};
                    for (uint32_t k = 0; k < RXVM_AUTO_MAX_ARGS; ++k)
                        cargs[k] = llvm::ConstantPointerNull::get(ptr);
                    uint32_t caller_arg_base = UINT32_MAX;

                    if (kind == AUTO_CALL_FIXED) {
                        const uint32_t arity = ins.flags;
                        call_argc = ir.getInt64(arity);
                        if (arity > 0) cargs[0] = read_ptr(ins.r1, ins.pc, true);
                        if (arity > 1) cargs[1] = read_ptr(ins.r2, ins.pc, true);
                        if (arity > 2) cargs[2] = read_ptr(ins.r3, ins.pc, true);
                        if (arity > 3) cargs[3] = read_ptr(ins.target0, ins.pc, true);
                        if (arity == 0 && ins.r0 != UINT32_MAX) {
                            if (is_unboxed(ins.r0)) {
                                if (ins.r0 < unboxed_vars.size() && unboxed_vars[ins.r0])
                                    ir.CreateStore(ir.getInt64(0), unboxed_vars[ins.r0]);
                            } else if (is_unboxed_f64(ins.r0)) {
                                if (ins.r0 < unboxed_f64_vars.size() && unboxed_f64_vars[ins.r0])
                                    ir.CreateStore(llvm::ConstantFP::get(f64, 0.0), unboxed_f64_vars[ins.r0]);
                            } else {
                                emit_slot_write_epoch(ins.r0);
                                auto *nr_ty = llvm::FunctionType::get(ir.getVoidTy(), {ptr, ptr}, false);
                                ir.CreateCall(ext_cb("rxvm_auto_cb_null_reg", nr_ty),
                                              {rt_arg, read_ptr(ins.r0, ins.pc)});
                            }
                        }
                    } else {
                        const uint32_t count_reg_orig = ins.r1;
                        auto *cnt_v = read_int(count_reg_orig, ins.pc);
                        const uint32_t win_base = count_reg_orig + 1;
                        caller_arg_base = win_base;
                        const uint32_t max_win = n_slots > win_base
                            ? std::min<uint32_t>(n_slots - win_base, RXVM_AUTO_MAX_ARGS) : 0;
                        guard_true(ir.CreateAnd(ir.CreateICmpSGE(cnt_v, ir.getInt64(0)),
                                                ir.CreateICmpULE(cnt_v, ir.getInt64(max_win))), ins.pc);
                        if (kind == AUTO_CALL_TYPED_COUNTED) {
                            const uint32_t uimm = static_cast<uint32_t>(ins.imm);
                            if (!((uimm & 0x300u) != 0u && (uimm & ~0x300u) == 0u)) {
                                emit_slot_write_epoch(ins.r2);
                            }
                            auto *tc = read_ptr(ins.r2, ins.pc, true);
                            emit_settp(tc, ins.imm);
                        }
                        call_argc = cnt_v;
                        const uint32_t load_win = std::min<uint32_t>(max_win, ins.flags);
                        for (uint32_t k = 0; k < load_win; ++k) {
                            if (is_used(win_base + k) && !is_any_unboxed(win_base + k)) {
                                cargs[k] = read_ptr(win_base + k, ins.pc);
                            }
                        }
                        for (uint32_t k = 4; k < load_win; ++k) {
                            ir.CreateStore(cargs[k], byte_gep(rt_arg, rt_off_extra_arg(k)));
                        }
                    }

                    const bool callee_ov_num = (callee_id < RXVM_AUTO_MAX_PROCS &&
                                                batch.callee_overrides_num != nullptr &&
                                                batch.callee_overrides_num[callee_id] != 0u);
                    if (!callee_ov_num) {
                        flush_num_ctx();
                    }
                    const bool res_unboxed = (ins.r0 == UINT32_MAX) || is_any_unboxed(ins.r0);
                    llvm::Value *callee_ret_cell = llvm::ConstantPointerNull::get(ptr);
                    if (ins.r0 != UINT32_MAX && !res_unboxed) {
                        emit_slot_write_epoch(ins.r0);
                        callee_ret_cell = read_ptr(ins.r0, ins.pc, true);
                    }

                    llvm::Value *call_res = nullptr;
                    auto *fty = auto_fn_type(ctx);
                    if (callee_id < RXVM_AUTO_MAX_PROCS && direct_callee_ok[callee_id]) {
                        call_res = ir.CreateCall(ext_proc_fn(callee_id),
                            {rt_arg, callee_ret_cell, call_argc, cargs[0], cargs[1], cargs[2], cargs[3]});
                    } else if (callee_id < RXVM_AUTO_MAX_PROCS) {
                        auto *ep = ir.CreateLoad(ptr, byte_gep(rt_arg, rt_off_proc_entry(callee_id)));
                        auto *fast_c = add_bb("call.jit");
                        auto *cold_c = add_bb("call.cold");
                        auto *join_c = add_bb("call.join");
                        ir.CreateCondBr(ir.CreateIsNotNull(ep), fast_c, cold_c, hot_branch);
                        ir.SetInsertPoint(fast_c);
                        auto *r_fast = ir.CreateCall(fty, ep,
                            {rt_arg, callee_ret_cell, call_argc, cargs[0], cargs[1], cargs[2], cargs[3]});
                        ir.CreateBr(join_c);
                        ir.SetInsertPoint(cold_c);
                        if (callee_ov_num) {
                            flush_num_ctx();
                        }
                        auto *cty = llvm::FunctionType::get(i64, {ptr, i32, i32, i32, ptr, i64, ptr, ptr, ptr, ptr}, false);
                        auto *r_cold = ir.CreateCall(ext_cb("rxvm_auto_cb_call_cold", cty),
                            {rt_arg, ir.getInt32(desc.proc_id), ir.getInt32(return_pc), ir.getInt32(callee_id),
                             callee_ret_cell, call_argc, cargs[0], cargs[1], cargs[2], cargs[3]});
                        ir.CreateBr(join_c);
                        ir.SetInsertPoint(join_c);
                        auto *phi = ir.CreatePHI(i64, 2);
                        phi->addIncoming(r_fast, fast_c);
                        phi->addIncoming(r_cold, cold_c);
                        call_res = phi;
                    } else {
                        branch_deopt(ins.pc);
                        break;
                    }

                    auto *ok_bb = add_bb("call.ok");
                    auto *cdeopt_bb = add_bb("call.deopt");
                    ir.CreateCondBr(ir.CreateICmpEQ(call_res, ir.getInt64(RXVM_AUTO_OK)), ok_bb, cdeopt_bb, hot_branch);
                    caller_deopts.push_back({cdeopt_bb, return_pc, caller_arg_base, ins.r0});
                    ir.SetInsertPoint(ok_bb);
                    if (ins.r0 != UINT32_MAX && is_unboxed(ins.r0)) {
                        auto *rv = ir.CreateLoad(i64, byte_gep(rt_arg, offsetof(rxvm_auto_runtime_abi, ret_int_out)));
                        ir.CreateStore(rv, unboxed_vars[ins.r0]);
                    } else if (ins.r0 != UINT32_MAX && is_unboxed_f64(ins.r0)) {
                        auto *rfv = ir.CreateLoad(f64, byte_gep(rt_arg, offsetof(rxvm_auto_runtime_abi, ret_float_out)));
                        ir.CreateStore(rfv, unboxed_f64_vars[ins.r0]);
                    }
                    break;
                }
                case AUTO_OP_VM_HELPER: {
                    auto get_v = [&](uint32_t reg) -> llvm::Value * {
                        if (reg == UINT32_MAX || is_any_unboxed(reg)) return llvm::ConstantPointerNull::get(ptr);
                        return read_ptr(reg, ins.pc);
                    };
                    if (ins.r0 != UINT32_MAX && !is_any_unboxed(ins.r0)) {
                        emit_slot_write_epoch(ins.r0);
                    }
                    if ((ins.flags & 64u) && ins.r1 != UINT32_MAX && !is_any_unboxed(ins.r1)) {
                        emit_slot_write_epoch(ins.r1);
                    }
                    if ((ins.flags & 8u) != 0u) {
                        flush_num_ctx();
                    }
                    const bool out_unboxed_i64 = (ins.r0 != UINT32_MAX && (ins.flags & 4u) && is_unboxed(ins.r0));
                    const bool out_unboxed_f64 = (ins.r0 != UINT32_MAX && (ins.flags & 4u) && is_unboxed_f64(ins.r0));
                    if (out_unboxed_i64 && ins.r0 < unboxed_vars.size() && unboxed_vars[ins.r0]) {
                        ir.CreateStore(ir.CreateLoad(i64, unboxed_vars[ins.r0]),
                                       byte_gep(rt_arg, offsetof(rxvm_auto_runtime_abi, helper_int_out)));
                    } else if (out_unboxed_f64 && ins.r0 < unboxed_f64_vars.size() && unboxed_f64_vars[ins.r0]) {
                        ir.CreateStore(ir.CreateBitCast(ir.CreateLoad(f64, unboxed_f64_vars[ins.r0]), i64),
                                       byte_gep(rt_arg, offsetof(rxvm_auto_runtime_abi, helper_int_out)));
                    }
                    auto *v0 = get_v(ins.r0);
                    auto *v1 = get_v(ins.r1);
                    auto *v2 = get_v(ins.r2);
                    auto *v3 = (ins.flags & 32u) ? llvm::ConstantPointerNull::get(ptr) : get_v(ins.r3);
                    llvm::Value *imm_arg = ir.getInt64(ins.imm);
                    if (ins.flags & 1u) {
                        imm_arg = is_unboxed_f64(ins.r1)
                            ? ir.CreateBitCast(read_float(ins.r1, ins.pc), i64)
                            : read_int(ins.r1, ins.pc);
                    } else if (ins.flags & 2u) {
                        imm_arg = read_int(ins.r2, ins.pc);
                    } else if (ins.flags & 32u) {
                        imm_arg = ir.CreateAdd(read_int(ins.r3, ins.pc), ir.getInt64(ins.imm));
                    }
                    uint32_t packed_op = ins.aux | (static_cast<uint32_t>(ins.flags) << 24);
                    auto *hlp_ty = llvm::FunctionType::get(i32, {ptr, i32, i32, i32, ptr, ptr, ptr, ptr, i64}, false);
                    auto *rc = ir.CreateCall(ext_cb("rxvm_auto_cb_exec_helper", hlp_ty),
                        {rt_arg, ir.getInt32(desc.proc_id), ir.getInt32(ins.pc), ir.getInt32(packed_op),
                         v0, v1, v2, v3, imm_arg});
                    guard_true(ir.CreateICmpSGE(rc, ir.getInt32(0)), ins.pc);
                    if (out_unboxed_i64 && ins.r0 < unboxed_vars.size() && unboxed_vars[ins.r0]) {
                        auto *hv = ir.CreateLoad(i64, byte_gep(rt_arg, offsetof(rxvm_auto_runtime_abi, helper_int_out)));
                        ir.CreateStore(hv, unboxed_vars[ins.r0]);
                    } else if (out_unboxed_f64 && ins.r0 < unboxed_f64_vars.size() && unboxed_f64_vars[ins.r0]) {
                        auto *hv = ir.CreateLoad(i64, byte_gep(rt_arg, offsetof(rxvm_auto_runtime_abi, helper_int_out)));
                        ir.CreateStore(ir.CreateBitCast(hv, f64), unboxed_f64_vars[ins.r0]);
                    }
                    break;
                }
            }
        }

        if (open) {
            emit_leave_frame();
            emit_return_pair(ir.getInt64(RXVM_AUTO_OK), ir.getInt64(0));
        }

        if (!leaf_deopts.empty() || !caller_deopts.empty()) {
            auto *mat_bb = add_bb("deopt.materialize");
            std::vector<std::pair<llvm::BasicBlock *, llvm::Value *>> frame_incomings;
            std::vector<std::pair<llvm::BasicBlock *, llvm::Value *>> retreg_incomings;

            if (!leaf_deopts.empty()) {
                auto *leaf_bb = add_bb("deopt.leaf");
                for (const auto &e : leaf_deopts) {
                    ir.SetInsertPoint(e.from);
                    ir.CreateBr(leaf_bb);
                }
                ir.SetInsertPoint(leaf_bb);
                auto *pc_phi = ir.CreatePHI(i32, static_cast<unsigned>(leaf_deopts.size()), "deopt.pc");
                for (const auto &e : leaf_deopts) {
                    pc_phi->addIncoming(ir.getInt32(e.pc), e.from);
                }
                llvm::Value *wf_v = desc.needs_warm_frame
                    ? static_cast<llvm::Value *>(ir.CreateLoad(ptr, wf_var))
                    : static_cast<llvm::Value *>(llvm::ConstantPointerNull::get(ptr));
                auto *nlo = ir.CreateLoad(i64, cur_num_lo);
                auto *nhi = ir.CreateLoad(i32, cur_num_hi);
                auto *dl_ty = llvm::FunctionType::get(ptr, {ptr, i32, i32, i32, ptr, i64, i32}, false);
                auto *f_leaf = ir.CreateCall(ext_cb("rxvm_auto_cb_deopt_leaf", dl_ty),
                    {rt_arg, ir.getInt32(desc.proc_id), pc_phi, ir.CreateTrunc(argc_arg, i32), wf_v, nlo, nhi});
                ir.CreateBr(mat_bb);
                frame_incomings.push_back({leaf_bb, f_leaf});
                retreg_incomings.push_back({leaf_bb, ir.getInt32(UINT32_MAX)});
            }

            if (!caller_deopts.empty()) {
                auto *caller_bb = add_bb("deopt.caller");
                for (const auto &e : caller_deopts) {
                    ir.SetInsertPoint(e.from);
                    ir.CreateBr(caller_bb);
                }
                ir.SetInsertPoint(caller_bb);
                const auto c_cnt = static_cast<unsigned>(caller_deopts.size());
                auto *rpc_phi = ir.CreatePHI(i32, c_cnt, "ret.pc");
                auto *abase_phi = ir.CreatePHI(i32, c_cnt, "arg.base");
                auto *rreg_phi = ir.CreatePHI(i32, c_cnt, "ret.reg");
                for (const auto &e : caller_deopts) {
                    rpc_phi->addIncoming(ir.getInt32(e.return_pc), e.from);
                    abase_phi->addIncoming(ir.getInt32(e.caller_arg_base), e.from);
                    rreg_phi->addIncoming(ir.getInt32(e.ret_reg), e.from);
                }
                llvm::Value *wf_v = desc.needs_warm_frame
                    ? static_cast<llvm::Value *>(ir.CreateLoad(ptr, wf_var))
                    : static_cast<llvm::Value *>(llvm::ConstantPointerNull::get(ptr));
                auto *nlo = ir.CreateLoad(i64, cur_num_lo);
                auto *nhi = ir.CreateLoad(i32, cur_num_hi);
                auto *dc_ty = llvm::FunctionType::get(ptr, {ptr, i32, i32, i32, i32, ptr, i64, i32}, false);
                auto *f_caller = ir.CreateCall(ext_cb("rxvm_auto_cb_deopt_caller", dc_ty),
                    {rt_arg, ir.getInt32(desc.proc_id), rpc_phi, abase_phi, ir.CreateTrunc(argc_arg, i32),
                     wf_v, nlo, nhi});
                ir.CreateBr(mat_bb);
                frame_incomings.push_back({caller_bb, f_caller});
                retreg_incomings.push_back({caller_bb, rreg_phi});
            }

            ir.SetInsertPoint(mat_bb);
            const auto m_cnt = static_cast<unsigned>(frame_incomings.size());
            auto *f_phi = ir.CreatePHI(ptr, m_cnt, "mat.f");
            auto *rr_phi = ir.CreatePHI(i32, m_cnt, "mat.rr");
            for (size_t idx = 0; idx < frame_incomings.size(); ++idx) {
                f_phi->addIncoming(frame_incomings[idx].second, frame_incomings[idx].first);
                rr_phi->addIncoming(retreg_incomings[idx].second, retreg_incomings[idx].first);
            }

            auto *have_f = add_bb("mat.write");
            auto *done_f = add_bb("mat.done");
            ir.CreateCondBr(ir.CreateIsNotNull(f_phi), have_f, done_f);
            ir.SetInsertPoint(have_f);
            auto *f_base = ir.CreateLoad(ptr, byte_gep(f_phi, lay.frame_baselocals_offset));
            auto *f_locs = ir.CreateLoad(ptr, byte_gep(f_phi, lay.frame_locals_offset));

            for (uint32_t r = 0; r < n_slots; ++r) {
                const bool is_arg_slot = (r >= desc.arg_reg && (r - desc.arg_reg) < max_formal &&
                                          incoming_args[r - desc.arg_reg] != nullptr);
                if (!is_used(r) || is_const_ptr(r)) {
                    if (is_arg_slot) {
                        uint32_t k = r - desc.arg_reg;
                        auto *bc = ir.CreateLoad(ptr, ir.CreateConstInBoundsGEP1_64(ptr, f_base, r));
                        auto *arg_v = incoming_args[k];
                        auto *present = ir.CreateAnd(ir.CreateICmpULT(ir.getInt64(k), argc_arg),
                                                     ir.CreateIsNotNull(arg_v));
                        auto *eff_arg = ir.CreateSelect(present, arg_v, bc);
                        ir.CreateStore(eff_arg, ir.CreateConstInBoundsGEP1_64(ptr, f_base, r));
                        ir.CreateStore(eff_arg, ir.CreateConstInBoundsGEP1_64(ptr, f_locs, r));
                    }
                    continue;
                }
                if (is_unboxed(r)) {
                    auto *bc = ir.CreateLoad(ptr, ir.CreateConstInBoundsGEP1_64(ptr, f_base, r));
                    emit_store_cell_int(bc, ir.CreateLoad(i64, unboxed_vars[r]), true);
                    ir.CreateStore(bc, ir.CreateConstInBoundsGEP1_64(ptr, f_locs, r));
                } else if (is_unboxed_f64(r)) {
                    auto *bc = ir.CreateLoad(ptr, ir.CreateConstInBoundsGEP1_64(ptr, f_base, r));
                    emit_store_cell_float(bc, ir.CreateLoad(f64, unboxed_f64_vars[r]), true);
                    ir.CreateStore(bc, ir.CreateConstInBoundsGEP1_64(ptr, f_locs, r));
                } else {
                    auto *bc = ir.CreateLoad(ptr, ir.CreateConstInBoundsGEP1_64(ptr, f_base, r));
                    auto *sp = ir.CreateLoad(ptr, slot_ptrs[r]);
                    if (is_arg_slot) {
                        uint32_t k = r - desc.arg_reg;
                        auto *arg_v = incoming_args[k];
                        auto *present = ir.CreateAnd(ir.CreateICmpULT(ir.getInt64(k), argc_arg),
                                                     ir.CreateIsNotNull(arg_v));
                        auto *eff_base = ir.CreateSelect(present, arg_v, bc);
                        ir.CreateStore(eff_base, ir.CreateConstInBoundsGEP1_64(ptr, f_base, r));
                        auto *not_omitted = ir.CreateICmpNE(sp, omitted_cell);
                        auto *eff_loc = ir.CreateSelect(ir.CreateAnd(ir.CreateIsNotNull(sp), not_omitted), sp, bc);
                        ir.CreateStore(eff_loc, ir.CreateConstInBoundsGEP1_64(ptr, f_locs, r));
                    } else {
                        auto *eff = ir.CreateSelect(ir.CreateIsNotNull(sp), sp, bc);
                        ir.CreateStore(eff, ir.CreateConstInBoundsGEP1_64(ptr, f_locs, r));
                    }
                }
            }
            const uint32_t a0 = desc.arg_reg - 1;
            auto *bc_a0 = ir.CreateLoad(ptr, ir.CreateConstInBoundsGEP1_64(ptr, f_base, a0));
            emit_store_cell_int(bc_a0, argc_arg, true);
            ir.CreateStore(bc_a0, ir.CreateConstInBoundsGEP1_64(ptr, f_locs, a0));

            if (!caller_deopts.empty()) {
                auto *br_ty = llvm::FunctionType::get(ir.getVoidTy(), {ptr, ptr, i32}, false);
                ir.CreateCall(ext_cb("rxvm_auto_cb_deopt_bind_return", br_ty),
                              {rt_arg, f_phi, rr_phi});
            }
            ir.CreateBr(done_f);

            ir.SetInsertPoint(done_f);
            auto *did_inc = ir.CreateZExt(ir.CreateLoad(ir.getInt1Ty(), inc_cd_var), i32);
            auto *cd2 = ir.CreateLoad(i32, cd_ptr);
            ir.CreateStore(ir.CreateSub(cd2, did_inc), cd_ptr);
            emit_return_pair(ir.getInt64(RXVM_AUTO_DEOPT), ir.getInt64(0));
        }
    }
};

void *create_auto_session_impl(const rxvm_auto_callbacks *callbacks) {
    const bool diag = auto_jit_diag_enabled();
    auto report_err = [&](const char *step, llvm::Error err) {
        if (diag) {
            llvm::errs() << "[rxvm_jit_auto] ORC session " << step << " failed: "
                         << llvm::toString(std::move(err)) << '\n';
        } else {
            llvm::consumeError(std::move(err));
        }
    };
    if (!callbacks) return nullptr;
    if (!native_target_ready()) {
        if (diag) {
            llvm::errs() << "[rxvm_jit_auto] ORC session native LLVM target initialization failed\n";
        }
        return nullptr;
    }
    auto builder = llvm::orc::JITTargetMachineBuilder::detectHost();
    if (!builder) {
        report_err("detectHost", builder.takeError());
        return nullptr;
    }
    const char *cg_env = std::getenv("CREXX_RXVM_JIT_AUTO_CGOPT");
    const int cg_opt = (cg_env && *cg_env) ? std::atoi(cg_env) : 1;
    builder->setCodeGenOptLevel(auto_select_cg_opt(cg_opt));
    builder->setRelocationModel(llvm::Reloc::PIC_);
    auto fast_builder = *builder;
    fast_builder.setCodeGenOptLevel(AutoCgOptLevel::None);
    auto tm_fast = fast_builder.createTargetMachine();
    if (!tm_fast) {
        report_err("fast TargetMachine creation", tm_fast.takeError());
        return nullptr;
    }
    auto tm = builder->createTargetMachine();
    if (!tm) {
        report_err("TargetMachine creation", tm.takeError());
        return nullptr;
    }
    llvm::orc::LLJITBuilder lljit_builder;
#if LLVM_VERSION_MAJOR < 18
    /* LLVM 16/17's default LLJIT JITLink setup constructs EPCEHFrameRegistrar::Create,
     * which queries dlopen(NULL)/dlsym for llvm_orc_registerEHFrameSectionWrapper.
     * Because rxvm_jit_orc is loaded as an isolated RTLD_LOCAL hidden-visibility plugin,
     * those wrapper symbols are intentionally absent from the host global symbol namespace.
     * Use InProcessEHFrameRegistrar directly so JITLink eh_frame registration succeeds
     * in-process without exporting LLVM symbols from rxvm. */
    const llvm::Triple &host_tt = builder->getTargetTriple();
    const bool use_jitlink =
        !host_tt.isOSBinFormatCOFF() &&
        (host_tt.getArch() == llvm::Triple::x86_64 ||
         host_tt.getArch() == llvm::Triple::aarch64 ||
         host_tt.getArch() == llvm::Triple::riscv64 ||
         host_tt.getArch() == llvm::Triple::loongarch64);
    if (use_jitlink) {
        builder->setCodeModel(llvm::CodeModel::Small);
        lljit_builder.setObjectLinkingLayerCreator(
            [](llvm::orc::ExecutionSession &es, const llvm::Triple &)
                -> llvm::Expected<std::unique_ptr<llvm::orc::ObjectLayer>> {
                auto layer = std::make_unique<llvm::orc::ObjectLinkingLayer>(es);
                layer->addPlugin(std::make_unique<llvm::orc::EHFrameRegistrationPlugin>(
                    es, std::make_unique<llvm::jitlink::InProcessEHFrameRegistrar>()));
                return std::unique_ptr<llvm::orc::ObjectLayer>(std::move(layer));
            });
    }
#endif
    lljit_builder.setJITTargetMachineBuilder(std::move(*builder));
    auto jit = lljit_builder.create();
    if (!jit) {
        report_err("LLJITBuilder::create", jit.takeError());
        return nullptr;
    }
    (*jit)->getExecutionSession().setErrorReporter(
        [diag](llvm::Error error) {
            if (diag) {
                llvm::errs() << "[rxvm_jit_auto] ORC ExecutionSession error: "
                             << llvm::toString(std::move(error)) << '\n';
            } else {
                llvm::consumeError(std::move(error));
            }
        });

    /* Register all host C runtime callbacks as absolute symbols in MainJITDylib
     * so emitted Mach-O / ELF object files are 100% ASLR-independent & cacheable! */
    auto &es = (*jit)->getExecutionSession();
    auto &jd = (*jit)->getMainJITDylib();
    llvm::orc::MangleAndInterner mangle(es, (*jit)->getDataLayout());
    llvm::orc::SymbolMap sym_map;
    auto add_cb = [&](const char *name, const void *fn_ptr) {
        sym_map[mangle(name)] = {
            llvm::orc::ExecutorAddr::fromPtr(fn_ptr),
            llvm::JITSymbolFlags::Exported | llvm::JITSymbolFlags::Callable
        };
    };
    add_cb("rxvm_auto_cb_acquire_warm_frame", reinterpret_cast<const void *>(callbacks->acquire_warm_frame));
    add_cb("rxvm_auto_cb_release_warm_frame_slow", reinterpret_cast<const void *>(callbacks->release_warm_frame_slow));
    add_cb("rxvm_auto_cb_exec_helper", reinterpret_cast<const void *>(callbacks->exec_helper));
    add_cb("rxvm_auto_cb_store_boxed_return", reinterpret_cast<const void *>(callbacks->store_boxed_return));
    add_cb("rxvm_auto_cb_store_scalar_return", reinterpret_cast<const void *>(callbacks->store_scalar_return));
    add_cb("rxvm_auto_cb_seq_const_slow", reinterpret_cast<const void *>(callbacks->seq_const_slow));
    add_cb("rxvm_auto_cb_req_const_slow", reinterpret_cast<const void *>(callbacks->req_const_slow));
    add_cb("rxvm_auto_cb_call_cold", reinterpret_cast<const void *>(callbacks->call_cold));
    add_cb("rxvm_auto_cb_call_native", reinterpret_cast<const void *>(callbacks->call_native));
    add_cb("rxvm_auto_cb_deopt_leaf", reinterpret_cast<const void *>(callbacks->deopt_leaf));
    add_cb("rxvm_auto_cb_deopt_caller", reinterpret_cast<const void *>(callbacks->deopt_caller));
    add_cb("rxvm_auto_cb_deopt_bind_return", reinterpret_cast<const void *>(callbacks->deopt_bind_return));
    add_cb("rxvm_auto_cb_null_reg", reinterpret_cast<const void *>(callbacks->null_reg));
    add_cb("rxvm_auto_cb_load_const_str", reinterpret_cast<const void *>(callbacks->load_const_str));
    add_cb("rxvm_auto_cb_scopy_reg", reinterpret_cast<const void *>(callbacks->scopy_reg));
    add_cb("rxvm_auto_cb_copy_reg", reinterpret_cast<const void *>(callbacks->copy_reg));
    add_cb("rxvm_auto_cb_set_int_slow", reinterpret_cast<const void *>(callbacks->set_int_slow));
    add_cb("rxvm_auto_cb_minlink_grow", reinterpret_cast<const void *>(callbacks->minlink_grow));
    add_cb("rxvm_auto_cb_store_float_return", reinterpret_cast<const void *>(callbacks->store_float_return));
    add_cb("rxvm_auto_cb_set_float_slow", reinterpret_cast<const void *>(callbacks->set_float_slow));
    add_cb("rxvm_auto_cb_fmath", reinterpret_cast<const void *>(callbacks->fmath));
    add_cb("rxvm_auto_cb_dcopy_reg", reinterpret_cast<const void *>(callbacks->dcopy_reg));
    add_cb("rxvm_auto_cb_dec_unary", reinterpret_cast<const void *>(callbacks->dec_unary));
    add_cb("rxvm_auto_cb_dec_rrr", reinterpret_cast<const void *>(callbacks->dec_rrr));
    add_cb("rxvm_auto_cb_dec_lit", reinterpret_cast<const void *>(callbacks->dec_lit));
    add_cb("rxvm_auto_cb_cow_detach_binary", reinterpret_cast<const void *>(callbacks->cow_detach_binary));
    add_cb("rxvm_auto_cb_get_int_slow", reinterpret_cast<const void *>(callbacks->get_int_slow));
    add_cb("rxvm_auto_cb_dcall", reinterpret_cast<const void *>(callbacks->dcall));
    add_cb("rxvm_auto_cb_set_int_cursor_slow", reinterpret_cast<const void *>(callbacks->set_int_cursor_slow));

    if (auto err = jd.define(llvm::orc::absoluteSymbols(std::move(sym_map)))) {
        report_err("MainJITDylib::define", std::move(err));
        return nullptr;
    }

    auto session = std::make_unique<AutoJitSession>();
    session->tm = std::move(*tm);
    session->tm_fast = std::move(*tm_fast);
    session->jit = std::move(*jit);
    session->cg_opt = cg_opt;
    return session.release();
}

void destroy_auto_session_impl(void *raw) {
    delete static_cast<AutoJitSession *>(raw);
}

static std::unique_ptr<llvm::MemoryBuffer> unwrap_compiled_obj(
        std::unique_ptr<llvm::MemoryBuffer> buf,
        const char *diag_prefix = nullptr) {
    (void)diag_prefix;
    return buf;
}

static std::unique_ptr<llvm::MemoryBuffer> unwrap_compiled_obj(
        llvm::Expected<std::unique_ptr<llvm::MemoryBuffer>> exp,
        const char *diag_prefix = nullptr) {
    if (!exp) {
        if (diag_prefix) {
            llvm::errs() << diag_prefix << llvm::toString(exp.takeError()) << '\n';
        } else {
            llvm::consumeError(exp.takeError());
        }
        return nullptr;
    }
    return std::move(*exp);
}

int compile_auto_batch_impl(void *raw, const rxvm_auto_batch *batch, rxvm_auto_fn *out_entries) {
    if (!raw || !batch || !batch->layout || !batch->callbacks || !batch->proc_count ||
        !batch->procs || !out_entries) {
        return 0;
    }
    if (batch->out_cache_hit) *batch->out_cache_hit = 0;

    auto *session = static_cast<AutoJitSession *>(raw);
    const uint64_t bid = ++session->next_batch_id;

    std::vector<const rxvm_auto_proc_desc *> leaf_map(RXVM_AUTO_MAX_PROCS, nullptr);
    std::vector<std::string> sym_names(batch->proc_count);
    for (uint32_t i = 0; i < batch->proc_count; ++i) {
        const auto &d = batch->procs[i];
        if (batch->abort_flag && __atomic_load_n(batch->abort_flag, __ATOMIC_RELAXED) != 0) {
            return 0;
        }
        if (d.proc_id >= RXVM_AUTO_MAX_PROCS) return 0;
        sym_names[i] = auto_proc_sym(d.proc_id);
        if (d.small_inlineable && !d.has_explicit_deopt) {
            leaf_map[d.proc_id] = &d;
        }
    }

    const auto t0 = std::chrono::steady_clock::now();
    uint32_t proc_hits = 0;
    double lower_ms_sum = 0.0;
    double opt_ms_sum = 0.0;
    double cg_ms_sum = 0.0;
    bool dumped_first_obj = false;

    llvm::orc::SimpleCompiler compiler(*session->tm);
    llvm::orc::SimpleCompiler fast_compiler(*(session->tm_fast ? session->tm_fast : session->tm));
    std::vector<uint8_t> local_direct_ok(RXVM_AUTO_MAX_PROCS, 0);
    std::vector<llvm::Function *> local_fns(RXVM_AUTO_MAX_PROCS, nullptr);

    for (uint32_t i = 0; i < batch->proc_count; ++i) {
        const auto &d = batch->procs[i];
        if (batch->abort_flag && __atomic_load_n(batch->abort_flag, __ATOMIC_RELAXED) != 0) {
            return 0;
        }
        std::vector<const rxvm_auto_proc_desc *> leaves;
        for (uint32_t k = 0; k < d.inst_count; ++k) {
            const auto &ins = d.insts[k];
            if (ins.op == AUTO_OP_CALL_DIRECT && ins.aux < RXVM_AUTO_MAX_PROCS &&
                ins.aux != d.proc_id && leaf_map[ins.aux] != nullptr) {
                const auto *lf = leaf_map[ins.aux];
                bool seen = false;
                for (const auto *ex : leaves) {
                    if (ex->proc_id == lf->proc_id) { seen = true; break; }
                }
                if (!seen) leaves.push_back(lf);
            }
        }

        local_direct_ok[d.proc_id] = d.has_explicit_deopt ? 0u : 1u;
        for (const auto *lf : leaves) local_direct_ok[lf->proc_id] = 1u;

        const uint64_t complexity = static_cast<uint64_t>(d.inst_count) *
                                    static_cast<uint64_t>(d.owned_locals + 4u);
        const bool use_fast_cg = (d.inst_count > 900u || complexity > 140000u) &&
                                 session->tm_fast != nullptr;

        const std::string cache_file = compute_proc_cache_file(
            *session, *batch, d, leaves, local_direct_ok, use_fast_cg);
        bool loaded_from_cache = false;
        if (!cache_file.empty()) {
            auto cached_buf = llvm::MemoryBuffer::getFile(cache_file);
            if (cached_buf && *cached_buf && (*cached_buf)->getBufferSize() > 0) {
                if (!dumped_first_obj && batch->dump_object_path && *batch->dump_object_path) {
                    dump_object(batch->dump_object_path, (*cached_buf)->getBuffer());
                    dumped_first_obj = true;
                }
                if (auto err = session->jit->addObjectFile(std::move(*cached_buf))) {
                    llvm::consumeError(std::move(err));
#ifndef _WIN32
                    (void)::unlink(cache_file.c_str());
#endif
                } else {
                    loaded_from_cache = true;
                    proc_hits++;
                }
            }
        }

        if (!loaded_from_cache) {
            const auto tl0 = std::chrono::steady_clock::now();
            auto ctx = std::make_unique<llvm::LLVMContext>();
            auto module = std::make_unique<llvm::Module>(
                "rxvm.auto_p_" + std::to_string(d.proc_id), *ctx);
            module->setDataLayout(session->jit->getDataLayout());
            auto_set_module_triple(*module, session->jit->getTargetTriple());

            auto *fty = auto_fn_type(*ctx);
            auto *main_fn = llvm::Function::Create(
                fty, llvm::Function::ExternalLinkage, sym_names[i], *module);
            local_fns[d.proc_id] = main_fn;

            for (const auto *lf : leaves) {
                auto *lfn = llvm::Function::Create(
                    fty, llvm::Function::InternalLinkage,
                    "rxvm_auto_inl_" + std::to_string(lf->proc_id), *module);
                lfn->addFnAttr(llvm::Attribute::AlwaysInline);
                local_fns[lf->proc_id] = lfn;
            }

            {
                AutoProcLower lower(*module, *batch, d, main_fn, local_fns.data(),
                                    local_direct_ok.data());
                lower.lower();
            }
            for (const auto *lf : leaves) {
                AutoProcLower llower(*module, *batch, *lf, local_fns[lf->proc_id],
                                     local_fns.data(), local_direct_ok.data());
                llower.lower();
            }

            local_fns[d.proc_id] = nullptr;
            for (const auto *lf : leaves) local_fns[lf->proc_id] = nullptr;

            const auto tl1 = std::chrono::steady_clock::now();
            if (llvm::verifyModule(*module, &llvm::errs())) {
                local_direct_ok[d.proc_id] = 0u;
                for (const auto *lf : leaves) local_direct_ok[lf->proc_id] = 0u;
                return 0;
            }
            const bool pass_ok = use_fast_cg
                ? optimize_auto_module(*module, session->tm_fast.get(), batch->opt_level > 0 ? 1 : 0)
                : optimize_auto_module(*module, session->tm.get(), batch->opt_level);
            if (!pass_ok) {
                local_direct_ok[d.proc_id] = 0u;
                for (const auto *lf : leaves) local_direct_ok[lf->proc_id] = 0u;
                return 0;
            }
            const auto tl2 = std::chrono::steady_clock::now();

            const bool diag = auto_jit_diag_enabled();
            std::unique_ptr<llvm::MemoryBuffer> obj_buf =
                unwrap_compiled_obj(use_fast_cg ? fast_compiler(*module) : compiler(*module),
                                    diag ? "[rxvm_jit_auto] object compilation failed: " : nullptr);
            if (!obj_buf || obj_buf->getBufferSize() == 0) {
                local_direct_ok[d.proc_id] = 0u;
                for (const auto *lf : leaves) local_direct_ok[lf->proc_id] = 0u;
                return 0;
            }
            if (!dumped_first_obj && batch->dump_object_path && *batch->dump_object_path) {
                dump_object(batch->dump_object_path, obj_buf->getBuffer());
                dumped_first_obj = true;
            }
            if (!cache_file.empty()) {
                write_cache_object_atomic(cache_file, obj_buf->getBuffer());
            }
            if (auto err = session->jit->addObjectFile(std::move(obj_buf))) {
                if (diag) {
                    llvm::errs() << "[rxvm_jit_auto] addObjectFile failed: "
                                 << llvm::toString(std::move(err)) << '\n';
                } else {
                    llvm::consumeError(std::move(err));
                }
                local_direct_ok[d.proc_id] = 0u;
                for (const auto *lf : leaves) local_direct_ok[lf->proc_id] = 0u;
                return 0;
            }
            const auto tl3 = std::chrono::steady_clock::now();
            lower_ms_sum += std::chrono::duration<double, std::milli>(tl1 - tl0).count();
            opt_ms_sum += std::chrono::duration<double, std::milli>(tl2 - tl1).count();
            cg_ms_sum += std::chrono::duration<double, std::milli>(tl3 - tl2).count();
        }

        local_direct_ok[d.proc_id] = 0u;
        for (const auto *lf : leaves) local_direct_ok[lf->proc_id] = 0u;
    }

    if (batch->abort_flag && __atomic_load_n(batch->abort_flag, __ATOMIC_RELAXED) != 0) {
        return 0;
    }
    for (uint32_t i = 0; i < batch->proc_count; ++i) {
        auto addr = session->jit->lookup(sym_names[i]);
        if (!addr || !*addr) {
            if (!addr) llvm::consumeError(addr.takeError());
            return 0;
        }
        out_entries[i] = addr->toPtr<rxvm_auto_fn>();
    }
    if (batch->out_cache_hit) *batch->out_cache_hit = static_cast<int>(proc_hits);

    const auto t_end = std::chrono::steady_clock::now();
    const char *st_env = std::getenv("CREXX_RXVM_JIT_AUTO_STATS");
    if (st_env && std::strcmp(st_env, "2") == 0) {
        double wall_ms = std::chrono::duration<double, std::milli>(t_end - t0).count();
        llvm::errs() << "  [batch " << bid << "] procs=" << batch->proc_count
                     << " hits=" << proc_hits
                     << " lower_ms=" << llvm::format("%.2f", lower_ms_sum)
                     << " opt_ms=" << llvm::format("%.2f", opt_ms_sum)
                     << " codegen_ms=" << llvm::format("%.2f", cg_ms_sum)
                     << " wall_ms=" << llvm::format("%.2f", wall_ms) << "\n";
    }
    return 1;
}

static bool write_object_file_atomic(llvm::StringRef dest_path,
                                     llvm::StringRef bytes,
                                     std::string *out_err = nullptr) {
    if (dest_path.empty() || bytes.empty()) {
        if (out_err) *out_err = "empty destination path or object payload";
        return false;
    }
    llvm::SmallString<256> parent_dir(dest_path);
    llvm::sys::path::remove_filename(parent_dir);
    if (!parent_dir.empty()) {
        if (std::error_code dir_ec = llvm::sys::fs::create_directories(parent_dir)) {
            if (out_err) {
                *out_err = "create_directories('" + std::string(parent_dir.str()) +
                           "') failed: " + dir_ec.message();
            }
            return false;
        }
    }
    llvm::SmallString<256> tmp_path;
    int fd = -1;
    if (std::error_code tmp_ec =
            llvm::sys::fs::createUniqueFile(llvm::Twine(dest_path) + ".tmp%%%%%%", fd, tmp_path)) {
        if (out_err) {
            *out_err = "createUniqueFile near '" + dest_path.str() +
                       "' failed: " + tmp_ec.message();
        }
        return false;
    }
    std::error_code io_ec;
    {
        llvm::raw_fd_ostream out(fd, /*shouldClose=*/true);
        out.write(bytes.data(), bytes.size());
        out.flush();
        if (out.has_error()) {
            io_ec = out.error();
            out.clear_error();
        }
    }
    if (io_ec) {
        if (out_err) {
            *out_err = "writing temporary object '" + std::string(tmp_path.str()) +
                       "' failed: " + io_ec.message();
        }
        (void)llvm::sys::fs::remove(tmp_path);
        return false;
    }
    if (std::error_code ren_ec = llvm::sys::fs::rename(tmp_path, dest_path)) {
        if (out_err) {
            *out_err = "renaming '" + std::string(tmp_path.str()) + "' to '" +
                       dest_path.str() + "' failed: " + ren_ec.message();
        }
        (void)llvm::sys::fs::remove(tmp_path);
        return false;
    }
    return true;
}

int emit_forge_object_impl(void *raw, const rxvm_forge_object_request *req) {
    (void)raw;
    if (!req || !req->batch || !req->batch->layout ||
        !req->package_symbol || !*req->package_symbol ||
        !req->output_object_path || !*req->output_object_path) {
        llvm::errs() << "ERROR: rxforge invalid object emission request\n";
        return 0;
    }
    const rxvm_auto_batch &batch = *req->batch;
    bool has_huge_proc = false;
    for (uint32_t i = 0; i < batch.proc_count; ++i) {
        const auto &d = batch.procs[i];
        const uint64_t comp = static_cast<uint64_t>(d.inst_count) *
                              static_cast<uint64_t>(d.owned_locals + 4u);
        if (d.inst_count > 1200u || comp > 180000u) {
            has_huge_proc = true;
            break;
        }
    }
    const AutoCgOptLevel cg_opt = auto_select_cg_opt(
        batch.opt_level <= 0 ? 0 : (has_huge_proc ? 1 : 2));

    std::unique_ptr<llvm::TargetMachine> tm;
    std::string tm_err;
    if (req->target_kind == RXVM_FORGE_TARGET_WASM32) {
        tm = create_wasm32_target_machine(cg_opt, &tm_err);
    } else {
        if (!native_target_ready()) {
            llvm::errs() << "ERROR: rxforge LLVM native target initialization failed\n";
            return 0;
        }
        auto host_jtmb = llvm::orc::JITTargetMachineBuilder::detectHost();
        if (!host_jtmb) {
            llvm::errs() << "ERROR: rxforge host target detection failed: "
                         << llvm::toString(host_jtmb.takeError()) << '\n';
            return 0;
        }
        host_jtmb->setRelocationModel(llvm::Reloc::PIC_);
        tm = create_aot_target_machine(*host_jtmb, cg_opt, &tm_err);
    }
    if (!tm) {
        llvm::errs() << "ERROR: rxforge target machine creation failed: "
                     << (tm_err.empty() ? std::string("unknown target error") : tm_err)
                     << '\n';
        return 0;
    }

    std::vector<uint8_t> all_direct_ok(RXVM_AUTO_MAX_PROCS, 0);
    for (uint32_t i = 0; i < batch.proc_count; ++i) {
        const auto &d = batch.procs[i];
        if (d.proc_id >= RXVM_AUTO_MAX_PROCS) {
            llvm::errs() << "ERROR: rxforge procedure ID " << d.proc_id
                         << " exceeds RXVM_AUTO_MAX_PROCS (" << RXVM_AUTO_MAX_PROCS << ")\n";
            return 0;
        }
        if (!d.has_explicit_deopt) all_direct_ok[d.proc_id] = 1u;
    }

    auto ctx = std::make_unique<llvm::LLVMContext>();
    auto mod = std::make_unique<llvm::Module>(
        std::string("rxvm.forge.") + req->package_symbol, *ctx);
    mod->setDataLayout(tm->createDataLayout());
    auto_set_module_triple(*mod, tm->getTargetTriple());

    auto *ptr = llvm::PointerType::getUnqual(*ctx);
    auto *fty = auto_fn_type(*ctx);
    const std::string prefix = (req->sym_prefix && *req->sym_prefix)
        ? std::string(req->sym_prefix)
        : std::string(req->package_symbol);

    std::vector<llvm::Function *> local_fns(RXVM_AUTO_MAX_PROCS, nullptr);
    std::vector<rxvm_forge_proc_meta> proc_metas(batch.proc_count ? batch.proc_count : 1u);
    std::vector<llvm::Constant *> fn_ptrs;
    fn_ptrs.reserve(batch.proc_count ? batch.proc_count : 1u);

    const bool sanitize_address = forge_host_asan_enabled(req->target_kind);

    /* Prototype 4: K-shard LPT-balanced parallel LLVM codegen for native rxforge */
    uint32_t num_jobs = 1u;
    if (req->target_kind == RXVM_FORGE_TARGET_NATIVE && !sanitize_address && batch.proc_count >= 16u) {
        const char *jobs_env = std::getenv("CREXX_RXFORGE_JOBS");
        if (jobs_env && *jobs_env) {
            int parsed = std::atoi(jobs_env);
            if (parsed > 1) num_jobs = std::min<uint32_t>(static_cast<uint32_t>(parsed), 16u);
        } else {
            uint32_t hw = std::thread::hardware_concurrency();
            num_jobs = std::min<uint32_t>(hw ? hw : 4u, 8u);
        }
        num_jobs = std::min<uint32_t>(num_jobs, batch.proc_count / 4u);
        if (num_jobs < 1u) num_jobs = 1u;
    }

    if (num_jobs > 1u) {
        auto ld_prog = llvm::sys::findProgramByName("ld");
        if (ld_prog) {
            const std::string prefix_sh = (req->sym_prefix && *req->sym_prefix)
                ? std::string(req->sym_prefix)
                : std::string(req->package_symbol);
            auto host_jtmb_exp = llvm::orc::JITTargetMachineBuilder::detectHost();
            if (!host_jtmb_exp) {
                llvm::consumeError(host_jtmb_exp.takeError());
            } else {
                host_jtmb_exp->setRelocationModel(llvm::Reloc::PIC_);
                const llvm::orc::JITTargetMachineBuilder base_jtmb = *host_jtmb_exp;

                /* Map proc_id -> index in batch.procs[] and LPT-pack across num_jobs shards */
                std::vector<int32_t> pid_to_idx(RXVM_AUTO_MAX_PROCS, -1);
                std::vector<uint32_t> order(batch.proc_count);
                for (uint32_t i = 0; i < batch.proc_count; ++i) {
                    pid_to_idx[batch.procs[i].proc_id] = static_cast<int32_t>(i);
                    order[i] = i;
                }
                auto weight_of = [&](uint32_t idx) -> uint64_t {
                    const auto &d = batch.procs[idx];
                    return static_cast<uint64_t>(d.inst_count) *
                           static_cast<uint64_t>(d.owned_locals + 8u) + 64u;
                };
                std::sort(order.begin(), order.end(), [&](uint32_t a, uint32_t b) {
                    return weight_of(a) > weight_of(b);
                });
                std::vector<uint64_t> shard_load(num_jobs, 0u);
                /* Give shard 0 a light initial bias for emitting _snap/_rxbin rodata */
                shard_load[0] = 2048u;
                std::vector<std::vector<uint32_t>> shard_indices(num_jobs);
                std::vector<uint32_t> pid_owner(RXVM_AUTO_MAX_PROCS, 0u);
                for (uint32_t idx : order) {
                    uint32_t best_s = 0u;
                    for (uint32_t s = 1u; s < num_jobs; ++s) {
                        if (shard_load[s] < shard_load[best_s]) best_s = s;
                    }
                    shard_indices[best_s].push_back(idx);
                    shard_load[best_s] += weight_of(idx);
                    pid_owner[batch.procs[idx].proc_id] = best_s;
                }

                std::vector<rxvm_forge_proc_meta> sh_proc_metas(batch.proc_count);
                for (uint32_t i = 0; i < batch.proc_count; ++i) {
                    const auto &d = batch.procs[i];
                    rxvm_forge_proc_meta pm{};
                    pm.proc_id = d.proc_id;
                    pm.start_pc = d.start_pc;
                    pm.inst_len = d.bytecode_span;
                    pm.needs_warm_frame = d.needs_warm_frame;
                    pm.has_explicit_deopt = d.has_explicit_deopt;
                    pm.memo_kind = d.memo_kind;
                    uint8_t has_fixed = 0u;
                    if (d.fixed_slot_ptrs) {
                        for (uint32_t r = 0; r < d.nominal_slots; ++r) {
                            if (d.fixed_slot_ptrs[r] != nullptr) { has_fixed = 1u; break; }
                        }
                    }
                    pm.has_fixed_slots = has_fixed;
                    pm.overrides_num_ctx = d.overrides_num_ctx;
                    sh_proc_metas[i] = pm;
                }

                std::vector<std::string> shard_paths(num_jobs);
                for (uint32_t s = 0; s < num_jobs; ++s) {
                    shard_paths[s] = std::string(req->output_object_path) +
                                     ".sh" + std::to_string(s) + ".o";
                }
                std::atomic<bool> any_failed{false};
                std::atomic<bool> ir_failed{false};
                int eff_opt_sh = batch.opt_level;
                if (has_huge_proc && eff_opt_sh > 1) eff_opt_sh = 1;

                auto compile_shard = [&](uint32_t s) {
                    if (any_failed.load(std::memory_order_relaxed)) return;
                    std::string err_s;
                    auto tm_s = create_aot_target_machine(base_jtmb, cg_opt, &err_s);
                    if (!tm_s) { any_failed.store(true); return; }

                    llvm::LLVMContext ctx_s;
                    llvm::Module mod_s(
                        std::string("rxvm.forge.") + req->package_symbol + ".sh" + std::to_string(s),
                        ctx_s);
                    mod_s.setDataLayout(tm_s->createDataLayout());
                    auto_set_module_triple(mod_s, tm_s->getTargetTriple());

                    auto *ptr_s = llvm::PointerType::getUnqual(ctx_s);
                    auto *fty_s = auto_fn_type(ctx_s);
                    std::vector<llvm::Function *> fns_s(RXVM_AUTO_MAX_PROCS, nullptr);
                    std::vector<llvm::Function *> canon_fns_s(RXVM_AUTO_MAX_PROCS, nullptr);

                    auto apply_inl_attrs = [&](llvm::Function *mfn, const rxvm_auto_proc_desc &d) {
                        const uint64_t comp = static_cast<uint64_t>(d.inst_count) *
                                              static_cast<uint64_t>(d.owned_locals + 4u);
                        if (d.inst_count > 1200u || comp > 180000u) {
                            mfn->addFnAttr(llvm::Attribute::NoInline);
                        } else if (d.small_inlineable && !d.has_explicit_deopt) {
                            if (batch.opt_level == 1) mfn->addFnAttr(llvm::Attribute::AlwaysInline);
                            else if (batch.opt_level >= 2) mfn->addFnAttr(llvm::Attribute::InlineHint);
                        }
                    };

                    /* 1. Create owned functions for shard s */
                    for (uint32_t idx : shard_indices[s]) {
                        const auto &d = batch.procs[idx];
                        auto *mfn = llvm::Function::Create(
                            fty_s, llvm::GlobalValue::ExternalLinkage,
                            "__rxforge_" + prefix_sh + "_p_" + std::to_string(d.proc_id), mod_s);
                        mfn->setVisibility(llvm::GlobalValue::HiddenVisibility);
                        apply_inl_attrs(mfn, d);
                        fns_s[d.proc_id] = mfn;
                        canon_fns_s[d.proc_id] = mfn;
                    }

                    /* 2. Scan direct calls: replicate tiny leaf helpers privately for inlining,
                     *    and declare hidden external prototypes for larger cross-shard callees. */
                    std::vector<uint32_t> work_q = shard_indices[s];
                    std::vector<uint32_t> replicated_indices;
                    for (size_t wi = 0; wi < work_q.size(); ++wi) {
                        const auto &d = batch.procs[work_q[wi]];
                        for (uint32_t k = 0; k < d.inst_count; ++k) {
                            const auto &ins = d.insts[k];
                            if (ins.op != AUTO_OP_CALL_DIRECT) continue;
                            uint32_t cid = ins.aux;
                            if (cid >= RXVM_AUTO_MAX_PROCS || !all_direct_ok[cid] || fns_s[cid]) continue;
                            int32_t cidx = pid_to_idx[cid];
                            if (cidx < 0) continue;
                            const auto &cd = batch.procs[static_cast<uint32_t>(cidx)];
                            if (cd.small_inlineable && !cd.has_explicit_deopt && cd.inst_count <= 48u) {
                                auto *ifn = llvm::Function::Create(
                                    fty_s, llvm::GlobalValue::InternalLinkage,
                                    "__rxforge_inl_" + prefix_sh + "_p_" + std::to_string(cid), mod_s);
                                apply_inl_attrs(ifn, cd);
                                fns_s[cid] = ifn;
                                replicated_indices.push_back(static_cast<uint32_t>(cidx));
                                work_q.push_back(static_cast<uint32_t>(cidx));
                            } else {
                                auto *efn = llvm::Function::Create(
                                    fty_s, llvm::GlobalValue::ExternalLinkage,
                                    "__rxforge_" + prefix_sh + "_p_" + std::to_string(cid), mod_s);
                                efn->setVisibility(llvm::GlobalValue::HiddenVisibility);
                                fns_s[cid] = efn;
                                canon_fns_s[cid] = efn;
                            }
                        }
                    }

                    /* 3. Lower owned and replicated procedures */
                    llvm::StringMap<llvm::GlobalVariable *> rodata_s;
                    for (uint32_t idx : shard_indices[s]) {
                        const auto &d = batch.procs[idx];
                        AutoProcLower lower(mod_s, batch, d, canon_fns_s[d.proc_id],
                                            fns_s.data(), all_direct_ok.data(),
                                            /*hidden=*/false, /*is_forge=*/true, &rodata_s);
                        lower.lower();
                    }
                    for (uint32_t idx : replicated_indices) {
                        const auto &cd = batch.procs[idx];
                        AutoProcLower lower(mod_s, batch, cd, fns_s[cd.proc_id],
                                            fns_s.data(), all_direct_ok.data(),
                                            /*hidden=*/false, /*is_forge=*/true, &rodata_s);
                        lower.lower();
                    }

                    /* 4. Shard 0 emits package metadata, snapshot globals, and optional main() */
                    if (s == 0u) {
                        std::vector<llvm::Constant *> sh_fn_ptrs;
                        sh_fn_ptrs.reserve(batch.proc_count ? batch.proc_count : 1u);
                        for (uint32_t i = 0; i < batch.proc_count; ++i) {
                            uint32_t pid = batch.procs[i].proc_id;
                            if (!canon_fns_s[pid]) {
                                auto *efn = llvm::Function::Create(
                                    fty_s, llvm::GlobalValue::ExternalLinkage,
                                    "__rxforge_" + prefix_sh + "_p_" + std::to_string(pid), mod_s);
                                efn->setVisibility(llvm::GlobalValue::HiddenVisibility);
                                canon_fns_s[pid] = efn;
                            }
                            sh_fn_ptrs.push_back(canon_fns_s[pid]);
                        }
                        if (sh_fn_ptrs.empty()) {
                            sh_fn_ptrs.push_back(llvm::ConstantPointerNull::get(ptr_s));
                        }

                        rxvm_forge_package_header hdr{};
                        hdr.magic = RXVM_FORGE_PACKAGE_MAGIC;
                        hdr.abi_version = RXVM_FORGE_ABI_VERSION;
                        hdr.module_count = req->module_count;
                        hdr.compiled_proc_count = batch.proc_count;
                        hdr.flags = req->target_kind | RXVM_FORGE_PKG_FLAG_WF_LINKS;
                        const bool has_native_snapshot = (req->snapshot != nullptr);
                        const bool strip_snapshot_pkg = (has_native_snapshot && req->strip_mode != 0);
                        if (has_native_snapshot) {
                            hdr.flags |= RXVM_FORGE_PKG_FLAG_HAS_SNAPSHOT;
                            if (strip_snapshot_pkg) hdr.flags |= RXVM_FORGE_PKG_FLAG_STRIPPED;
                        }
                        hdr.layout = *batch.layout;

                        auto *hdr_init = llvm::ConstantDataArray::get(
                            ctx_s, llvm::ArrayRef<uint8_t>(reinterpret_cast<const uint8_t *>(&hdr), sizeof(hdr)));
                        auto *hdr_gv = new llvm::GlobalVariable(
                            mod_s, hdr_init->getType(), true, llvm::GlobalValue::InternalLinkage,
                            hdr_init, prefix_sh + "_hdr");
                        hdr_gv->setAlignment(llvm::Align(8));

                        rxvm_forge_module_meta dummy_mod{};
                        const rxvm_forge_module_meta *mods_ptr =
                            (req->module_count && req->modules) ? req->modules : &dummy_mod;
                        const size_t mods_elems = (req->module_count && req->modules) ? req->module_count : 1u;
                        auto *mods_init = llvm::ConstantDataArray::get(
                            ctx_s, llvm::ArrayRef<uint8_t>(reinterpret_cast<const uint8_t *>(mods_ptr),
                                                           mods_elems * sizeof(rxvm_forge_module_meta)));
                        auto *mods_gv = new llvm::GlobalVariable(
                            mod_s, mods_init->getType(), true, llvm::GlobalValue::InternalLinkage,
                            mods_init, prefix_sh + "_mods");
                        mods_gv->setAlignment(llvm::Align(8));

                        auto *procs_init = llvm::ConstantDataArray::get(
                            ctx_s, llvm::ArrayRef<uint8_t>(reinterpret_cast<const uint8_t *>(sh_proc_metas.data()),
                                                           sh_proc_metas.size() * sizeof(rxvm_forge_proc_meta)));
                        auto *procs_gv = new llvm::GlobalVariable(
                            mod_s, procs_init->getType(), true, llvm::GlobalValue::InternalLinkage,
                            procs_init, prefix_sh + "_procs");
                        procs_gv->setAlignment(llvm::Align(8));

                        auto *fns_arr_ty = llvm::ArrayType::get(ptr_s, sh_fn_ptrs.size());
                        auto *fns_init = llvm::ConstantArray::get(fns_arr_ty, sh_fn_ptrs);
                        auto *fns_gv = new llvm::GlobalVariable(
                            mod_s, fns_arr_ty, true, llvm::GlobalValue::InternalLinkage,
                            fns_init, prefix_sh + "_fns");
                        fns_gv->setAlignment(llvm::Align(8));

                        llvm::Constant *rxbin_ptr_const = llvm::ConstantPointerNull::get(ptr_s);
                        size_t rxbin_len = 0u;
                        if (!strip_snapshot_pkg && req->rxbin_data && req->rxbin_size > 0u) {
                            auto *bin_init = llvm::ConstantDataArray::get(
                                ctx_s, llvm::ArrayRef<uint8_t>(req->rxbin_data, req->rxbin_size));
                            auto *bin_gv = new llvm::GlobalVariable(
                                mod_s, bin_init->getType(), true, llvm::GlobalValue::InternalLinkage,
                                bin_init, prefix_sh + "_rxbin");
                            bin_gv->setAlignment(llvm::Align(8));
                            rxbin_ptr_const = bin_gv;
                            rxbin_len = req->rxbin_size;
                        }

                        llvm::Constant *snap_ptr_const = llvm::ConstantPointerNull::get(ptr_s);
                        if (req->snapshot != nullptr) {
                            const rxvm_forge_snapshot_v1 *snap = req->snapshot;
                            auto *i32_s = llvm::Type::getInt32Ty(ctx_s);
                            auto *i64_s = llvm::Type::getInt64Ty(ctx_s);
                            auto emit_snap_bytes_gv = [&](const void *bytes, size_t len,
                                                          const std::string &name) -> llvm::Constant * {
                                if (!bytes || len == 0u) return llvm::ConstantPointerNull::get(ptr_s);
                                auto *init = llvm::ConstantDataArray::get(
                                    ctx_s, llvm::ArrayRef<uint8_t>(reinterpret_cast<const uint8_t *>(bytes), len));
                                auto *gv = new llvm::GlobalVariable(
                                    mod_s, init->getType(), true, llvm::GlobalValue::InternalLinkage, init, name);
                                gv->setAlignment(llvm::Align(8));
                                return gv;
                            };
                            auto emit_snap_ptrs_gv = [&](const std::vector<llvm::Constant *> &elems,
                                                         const std::string &name) -> llvm::Constant * {
                                if (elems.empty()) return llvm::ConstantPointerNull::get(ptr_s);
                                auto *arr_ty = llvm::ArrayType::get(ptr_s, elems.size());
                                auto *arr_init = llvm::ConstantArray::get(arr_ty, elems);
                                auto *gv = new llvm::GlobalVariable(
                                    mod_s, arr_ty, true, llvm::GlobalValue::InternalLinkage, arr_init, name);
                                gv->setAlignment(llvm::Align(8));
                                return gv;
                            };

                            std::vector<llvm::Constant *> pool_gvs;
                            pool_gvs.reserve(snap->pool_count);
                            for (uint32_t pi = 0u; pi < snap->pool_count; ++pi) {
                                pool_gvs.push_back(emit_snap_bytes_gv(
                                    snap->pool_ptrs ? snap->pool_ptrs[pi] : nullptr,
                                    snap->pool_sizes ? static_cast<size_t>(snap->pool_sizes[pi]) : 0u,
                                    prefix_sh + "_snap_pool_" + std::to_string(pi)));
                            }
                            std::vector<llvm::Constant *> graph_gvs;
                            graph_gvs.reserve(snap->graph_count);
                            for (uint32_t gi = 0u; gi < snap->graph_count; ++gi) {
                                graph_gvs.push_back(emit_snap_bytes_gv(
                                    snap->graph_ptrs ? snap->graph_ptrs[gi] : nullptr,
                                    snap->graph_sizes ? static_cast<size_t>(snap->graph_sizes[gi]) : 0u,
                                    prefix_sh + "_snap_graph_" + std::to_string(gi)));
                            }

                            auto *snap_ty = llvm::StructType::get(
                                ctx_s,
                                {i32_s, i32_s, i32_s, i32_s, i32_s, i32_s, i32_s, i32_s, i32_s, i32_s,
                                 i64_s, i64_s,
                                 ptr_s, ptr_s, ptr_s, ptr_s, ptr_s, ptr_s, ptr_s, ptr_s, ptr_s, ptr_s, ptr_s, ptr_s, ptr_s});
                            auto *snap_init = llvm::ConstantStruct::get(
                                snap_ty,
                                {llvm::ConstantInt::get(i32_s, snap->module_count),
                                 llvm::ConstantInt::get(i32_s, snap->pool_count),
                                 llvm::ConstantInt::get(i32_s, snap->graph_count),
                                 llvm::ConstantInt::get(i32_s, snap->proc_count),
                                 llvm::ConstantInt::get(i32_s, snap->global_count),
                                 llvm::ConstantInt::get(i32_s, snap->callable_count),
                                 llvm::ConstantInt::get(i32_s, snap->native_import_count),
                                 llvm::ConstantInt::get(i32_s, snap->flags),
                                 llvm::ConstantInt::get(i32_s, static_cast<uint32_t>(snap->main_mod_idx)),
                                 llvm::ConstantInt::get(i32_s, static_cast<uint32_t>(snap->main_proc_idx)),
                                 llvm::ConstantInt::get(i64_s, snap->code_blob_size),
                                 llvm::ConstantInt::get(i64_s, snap->strings_blob_size),
                                 emit_snap_ptrs_gv(pool_gvs, prefix_sh + "_snap_pool_ptrs"),
                                 emit_snap_bytes_gv(snap->pool_sizes, static_cast<size_t>(snap->pool_count) * sizeof(uint64_t), prefix_sh + "_snap_pool_sizes"),
                                 emit_snap_ptrs_gv(graph_gvs, prefix_sh + "_snap_graph_ptrs"),
                                 emit_snap_bytes_gv(snap->graph_sizes, static_cast<size_t>(snap->graph_count) * sizeof(uint64_t), prefix_sh + "_snap_graph_sizes"),
                                 emit_snap_bytes_gv(snap->graph_callable_begins, static_cast<size_t>(snap->graph_count) * sizeof(uint32_t), prefix_sh + "_snap_graph_cbeg"),
                                 emit_snap_bytes_gv(snap->graph_callable_counts, static_cast<size_t>(snap->graph_count) * sizeof(uint32_t), prefix_sh + "_snap_graph_ccnt"),
                                 emit_snap_bytes_gv(snap->code_blob, static_cast<size_t>(snap->code_blob_size), prefix_sh + "_snap_code"),
                                 emit_snap_bytes_gv(snap->strings_blob, static_cast<size_t>(snap->strings_blob_size), prefix_sh + "_snap_strings"),
                                 emit_snap_bytes_gv(snap->modules, static_cast<size_t>(snap->module_count) * sizeof(rxvm_forge_snap_module), prefix_sh + "_snap_mods"),
                                 emit_snap_bytes_gv(snap->procs, static_cast<size_t>(snap->proc_count) * sizeof(rxvm_forge_snap_proc), prefix_sh + "_snap_procs"),
                                 emit_snap_bytes_gv(snap->globals, static_cast<size_t>(snap->global_count) * sizeof(rxvm_forge_snap_global), prefix_sh + "_snap_globals"),
                                 emit_snap_bytes_gv(snap->callables, static_cast<size_t>(snap->callable_count) * sizeof(rxvm_forge_snap_callable), prefix_sh + "_snap_callables"),
                                 emit_snap_bytes_gv(snap->native_import_sym_offs, static_cast<size_t>(snap->native_import_count) * sizeof(uint32_t), prefix_sh + "_snap_native_syms")});
                            auto *snap_gv = new llvm::GlobalVariable(
                                mod_s, snap_ty, true, llvm::GlobalValue::InternalLinkage,
                                snap_init, prefix_sh + "_snap");
                            snap_gv->setAlignment(llvm::Align(8));
                            snap_ptr_const = snap_gv;
                        }

                        const unsigned ptr_bits = (batch.layout->ptr_size ? batch.layout->ptr_size : 8u) * 8u;
                        auto *word_ty = llvm::IntegerType::get(ctx_s, ptr_bits);
                        auto *pkg_ty = llvm::StructType::get(ctx_s, {ptr_s, ptr_s, ptr_s, ptr_s, ptr_s, word_ty, ptr_s});
                        auto *pkg_init = llvm::ConstantStruct::get(
                            pkg_ty, {hdr_gv, mods_gv, procs_gv, fns_gv, rxbin_ptr_const,
                                     llvm::ConstantInt::get(word_ty, rxbin_len), snap_ptr_const});
                        auto *pkg_gv = new llvm::GlobalVariable(
                            mod_s, pkg_ty, true, llvm::GlobalValue::ExternalLinkage,
                            pkg_init, req->package_symbol);
                        pkg_gv->setVisibility(llvm::GlobalValue::DefaultVisibility);
                        pkg_gv->setAlignment(llvm::Align(batch.layout->ptr_size ? batch.layout->ptr_size : 8u));

                        if (req->emit_main_entry) {
                            auto *i32_s = llvm::Type::getInt32Ty(ctx_s);
                            std::vector<llvm::Constant *> all_pkgs;
                            all_pkgs.reserve(1u + req->extra_pkg_count);
                            all_pkgs.push_back(pkg_gv);
                            for (uint32_t k = 0; k < req->extra_pkg_count; ++k) {
                                if (!req->extra_pkg_symbols || !req->extra_pkg_symbols[k] ||
                                    !*req->extra_pkg_symbols[k]) {
                                    any_failed.store(true);
                                    return;
                                }
                                llvm::GlobalVariable *ext_gv = mod_s.getNamedGlobal(req->extra_pkg_symbols[k]);
                                if (!ext_gv) {
                                    ext_gv = new llvm::GlobalVariable(
                                        mod_s, pkg_ty, true, llvm::GlobalValue::ExternalLinkage,
                                        nullptr, req->extra_pkg_symbols[k]);
                                    ext_gv->setAlignment(
                                        llvm::Align(batch.layout->ptr_size ? batch.layout->ptr_size : 8u));
                                }
                                all_pkgs.push_back(ext_gv);
                            }
                            auto *pkgs_arr_ty = llvm::ArrayType::get(ptr_s, all_pkgs.size());
                            auto *pkgs_init = llvm::ConstantArray::get(pkgs_arr_ty, all_pkgs);
                            auto *pkgs_gv = new llvm::GlobalVariable(
                                mod_s, pkgs_arr_ty, true, llvm::GlobalValue::InternalLinkage,
                                pkgs_init, prefix_sh + "_entry_pkgs");
                            pkgs_gv->setAlignment(llvm::Align(batch.layout->ptr_size ? batch.layout->ptr_size : 8u));

                            auto *main_fty = llvm::FunctionType::get(i32_s, {i32_s, ptr_s}, false);
                            auto *main_fn = llvm::Function::Create(
                                main_fty, llvm::GlobalValue::ExternalLinkage, "main", mod_s);
                            main_fn->setVisibility(llvm::GlobalValue::DefaultVisibility);

                            auto *entry_fty = llvm::FunctionType::get(i32_s, {i32_s, ptr_s, i32_s, ptr_s}, false);
                            auto entry_callee = mod_s.getOrInsertFunction("rxvm_forge_entry_main", entry_fty);

                            llvm::IRBuilder<> main_ir(ctx_s);
                            auto *main_bb = llvm::BasicBlock::Create(ctx_s, "entry", main_fn);
                            main_ir.SetInsertPoint(main_bb);
                            auto *rc_val = main_ir.CreateCall(
                                entry_callee,
                                {main_fn->getArg(0),
                                 main_fn->getArg(1),
                                 llvm::ConstantInt::get(i32_s, static_cast<uint32_t>(all_pkgs.size())),
                                 pkgs_gv});
                            main_ir.CreateRet(rc_val);
                        }
                    }

                    if (llvm::verifyModule(mod_s, &llvm::errs())) {
                        ir_failed.store(true);
                        any_failed.store(true);
                        return;
                    }
                    if (!optimize_auto_module(mod_s, tm_s.get(), eff_opt_sh, /*sanitize_address=*/false)) {
                        any_failed.store(true);
                        return;
                    }
                    llvm::orc::SimpleCompiler compiler_s(*tm_s);
                    std::unique_ptr<llvm::MemoryBuffer> obj_s =
                        unwrap_compiled_obj(compiler_s(mod_s), "ERROR: rxforge shard codegen failed: ");
                    if (!obj_s || obj_s->getBufferSize() == 0) {
                        any_failed.store(true);
                        return;
                    }
                    std::string wr_err;
                    if (!write_object_file_atomic(shard_paths[s], obj_s->getBuffer(), &wr_err)) {
                        llvm::errs() << "ERROR: rxforge shard write failed: " << wr_err << '\n';
                        any_failed.store(true);
                        return;
                    }
                };

                std::vector<std::thread> workers;
                workers.reserve(num_jobs - 1u);
                for (uint32_t s = 1u; s < num_jobs; ++s) {
                    workers.emplace_back(compile_shard, s);
                }
                compile_shard(0u);
                for (auto &th : workers) th.join();

                bool merged_ok = false;
                if (!any_failed.load(std::memory_order_relaxed)) {
                    std::string merged_tmp = std::string(req->output_object_path) + ".merged.tmp.o";
                    std::vector<llvm::StringRef> ld_args;
                    ld_args.reserve(num_jobs + 4u);
                    ld_args.push_back(*ld_prog);
                    ld_args.push_back("-r");
                    ld_args.push_back("-o");
                    ld_args.push_back(merged_tmp);
                    for (uint32_t s = 0; s < num_jobs; ++s) {
                        ld_args.push_back(shard_paths[s]);
                    }
                    std::string ld_err;
                    int ld_rc = llvm::sys::ExecuteAndWait(*ld_prog, ld_args, std::nullopt, {}, 0, 0, &ld_err);
                    if (ld_rc == 0 && !llvm::sys::fs::rename(merged_tmp, req->output_object_path)) {
                        merged_ok = true;
                    } else {
                        (void)llvm::sys::fs::remove(merged_tmp);
                    }
                }
                for (uint32_t s = 0; s < num_jobs; ++s) {
                    (void)llvm::sys::fs::remove(shard_paths[s]);
                }
                if (merged_ok) {
                    if (std::getenv("CREXX_QA_FORGE_CPU") &&
                        tm->getTargetCPU() == "x86-64" && tm->getTargetFeatureString().empty()) {
                        llvm::errs() << "CREXX_QA_FORGE_CPU=x86-64\n";
                    }
                    return 1;
                }
                if (ir_failed.load(std::memory_order_relaxed)) {
                    return 0;
                }
                /* Fall back gracefully to single-module emission if ld -r is unavailable */
            }
        }
    }

    for (uint32_t i = 0; i < batch.proc_count; ++i) {
        const auto &d = batch.procs[i];
        auto *mfn = llvm::Function::Create(
            fty, llvm::GlobalValue::InternalLinkage,
            prefix + "_p_" + std::to_string(d.proc_id), *mod);
        if (sanitize_address) {
            mfn->addFnAttr(llvm::Attribute::SanitizeAddress);
        }
        const uint64_t comp = static_cast<uint64_t>(d.inst_count) *
                              static_cast<uint64_t>(d.owned_locals + 4u);
        if (d.inst_count > 1200u || comp > 180000u) {
            mfn->addFnAttr(llvm::Attribute::NoInline);
            has_huge_proc = true;
        } else if (d.small_inlineable && !d.has_explicit_deopt) {
            if (batch.opt_level == 1) {
                mfn->addFnAttr(llvm::Attribute::AlwaysInline);
            } else if (batch.opt_level >= 2) {
                mfn->addFnAttr(llvm::Attribute::InlineHint);
            }
        }
        local_fns[d.proc_id] = mfn;
        fn_ptrs.push_back(mfn);

        rxvm_forge_proc_meta pm{};
        pm.proc_id = d.proc_id;
        pm.start_pc = d.start_pc;
        pm.inst_len = d.bytecode_span;
        pm.needs_warm_frame = d.needs_warm_frame;
        pm.has_explicit_deopt = d.has_explicit_deopt;
        pm.memo_kind = d.memo_kind;
        uint8_t has_fixed = 0u;
        if (d.fixed_slot_ptrs) {
            for (uint32_t r = 0; r < d.nominal_slots; ++r) {
                if (d.fixed_slot_ptrs[r] != nullptr) { has_fixed = 1u; break; }
            }
        }
        pm.has_fixed_slots = has_fixed;
        pm.overrides_num_ctx = d.overrides_num_ctx;
        proc_metas[i] = pm;
    }
    if (fn_ptrs.empty()) {
        fn_ptrs.push_back(llvm::ConstantPointerNull::get(ptr));
    }

    llvm::StringMap<llvm::GlobalVariable *> forge_rodata;
    for (uint32_t i = 0; i < batch.proc_count; ++i) {
        const auto &d = batch.procs[i];
        AutoProcLower lower(*mod, batch, d, local_fns[d.proc_id],
                            local_fns.data(), all_direct_ok.data(),
                            /*hidden=*/false, /*is_forge=*/true, &forge_rodata);
        lower.lower();
    }

    rxvm_forge_package_header hdr{};
    hdr.magic = RXVM_FORGE_PACKAGE_MAGIC;
    hdr.abi_version = RXVM_FORGE_ABI_VERSION;
    hdr.module_count = req->module_count;
    hdr.compiled_proc_count = batch.proc_count;
    hdr.flags = req->target_kind | RXVM_FORGE_PKG_FLAG_WF_LINKS;
    const bool has_native_snapshot =
        (req->snapshot != nullptr && req->target_kind == RXVM_FORGE_TARGET_NATIVE);
    const bool strip_snapshot_pkg = (has_native_snapshot && req->strip_mode != 0);
    if (has_native_snapshot) {
        hdr.flags |= RXVM_FORGE_PKG_FLAG_HAS_SNAPSHOT;
        if (strip_snapshot_pkg) {
            hdr.flags |= RXVM_FORGE_PKG_FLAG_STRIPPED;
        }
    }
    hdr.layout = *batch.layout;

    auto *hdr_init = llvm::ConstantDataArray::get(
        *ctx, llvm::ArrayRef<uint8_t>(reinterpret_cast<const uint8_t *>(&hdr), sizeof(hdr)));
    auto *hdr_gv = new llvm::GlobalVariable(
        *mod, hdr_init->getType(), true, llvm::GlobalValue::InternalLinkage,
        hdr_init, prefix + "_hdr");
    hdr_gv->setAlignment(llvm::Align(8));

    rxvm_forge_module_meta dummy_mod{};
    const rxvm_forge_module_meta *mods_ptr =
        (req->module_count && req->modules) ? req->modules : &dummy_mod;
    const size_t mods_elems = (req->module_count && req->modules) ? req->module_count : 1u;
    auto *mods_init = llvm::ConstantDataArray::get(
        *ctx, llvm::ArrayRef<uint8_t>(reinterpret_cast<const uint8_t *>(mods_ptr),
                                      mods_elems * sizeof(rxvm_forge_module_meta)));
    auto *mods_gv = new llvm::GlobalVariable(
        *mod, mods_init->getType(), true, llvm::GlobalValue::InternalLinkage,
        mods_init, prefix + "_mods");
    mods_gv->setAlignment(llvm::Align(8));

    auto *procs_init = llvm::ConstantDataArray::get(
        *ctx, llvm::ArrayRef<uint8_t>(reinterpret_cast<const uint8_t *>(proc_metas.data()),
                                      proc_metas.size() * sizeof(rxvm_forge_proc_meta)));
    auto *procs_gv = new llvm::GlobalVariable(
        *mod, procs_init->getType(), true, llvm::GlobalValue::InternalLinkage,
        procs_init, prefix + "_procs");
    procs_gv->setAlignment(llvm::Align(8));

    auto *fns_arr_ty = llvm::ArrayType::get(ptr, fn_ptrs.size());
    auto *fns_init = llvm::ConstantArray::get(fns_arr_ty, fn_ptrs);
    auto *fns_gv = new llvm::GlobalVariable(
        *mod, fns_arr_ty, true, llvm::GlobalValue::InternalLinkage,
        fns_init, prefix + "_fns");
    fns_gv->setAlignment(llvm::Align(8));

    llvm::Constant *rxbin_ptr_const = llvm::ConstantPointerNull::get(ptr);
    size_t rxbin_len = 0u;
    if (!strip_snapshot_pkg && req->rxbin_data && req->rxbin_size > 0u) {
        auto *bin_init = llvm::ConstantDataArray::get(
            *ctx, llvm::ArrayRef<uint8_t>(req->rxbin_data, req->rxbin_size));
        auto *bin_gv = new llvm::GlobalVariable(
            *mod, bin_init->getType(), true, llvm::GlobalValue::InternalLinkage,
            bin_init, prefix + "_rxbin");
        bin_gv->setAlignment(llvm::Align(8));
        rxbin_ptr_const = bin_gv;
        rxbin_len = req->rxbin_size;
    }

    static_assert(sizeof(rxvm_forge_snapshot_v1) == 56u + 13u * sizeof(void *),
                  "packed rxvm_forge_snapshot_v1 native ABI layout");
    llvm::Constant *snap_ptr_const = llvm::ConstantPointerNull::get(ptr);
    if (req->snapshot != nullptr && req->target_kind == RXVM_FORGE_TARGET_NATIVE) {
        const rxvm_forge_snapshot_v1 *snap = req->snapshot;
        auto *i32 = llvm::Type::getInt32Ty(*ctx);
        auto *i64 = llvm::Type::getInt64Ty(*ctx);
        auto emit_snap_bytes_gv = [&](const void *bytes, size_t len,
                                      const std::string &name) -> llvm::Constant * {
            if (!bytes || len == 0u) return llvm::ConstantPointerNull::get(ptr);
            auto *init = llvm::ConstantDataArray::get(
                *ctx, llvm::ArrayRef<uint8_t>(reinterpret_cast<const uint8_t *>(bytes), len));
            auto *gv = new llvm::GlobalVariable(
                *mod, init->getType(), true, llvm::GlobalValue::InternalLinkage, init, name);
            gv->setAlignment(llvm::Align(8));
            return gv;
        };
        auto emit_snap_ptrs_gv = [&](const std::vector<llvm::Constant *> &elems,
                                     const std::string &name) -> llvm::Constant * {
            if (elems.empty()) return llvm::ConstantPointerNull::get(ptr);
            auto *arr_ty = llvm::ArrayType::get(ptr, elems.size());
            auto *arr_init = llvm::ConstantArray::get(arr_ty, elems);
            auto *gv = new llvm::GlobalVariable(
                *mod, arr_ty, true, llvm::GlobalValue::InternalLinkage, arr_init, name);
            gv->setAlignment(llvm::Align(8));
            return gv;
        };

        std::vector<llvm::Constant *> pool_gvs;
        pool_gvs.reserve(snap->pool_count);
        for (uint32_t pi = 0u; pi < snap->pool_count; ++pi) {
            pool_gvs.push_back(emit_snap_bytes_gv(
                snap->pool_ptrs ? snap->pool_ptrs[pi] : nullptr,
                snap->pool_sizes ? static_cast<size_t>(snap->pool_sizes[pi]) : 0u,
                prefix + "_snap_pool_" + std::to_string(pi)));
        }

        std::vector<llvm::Constant *> graph_gvs;
        graph_gvs.reserve(snap->graph_count);
        for (uint32_t gi = 0u; gi < snap->graph_count; ++gi) {
            graph_gvs.push_back(emit_snap_bytes_gv(
                snap->graph_ptrs ? snap->graph_ptrs[gi] : nullptr,
                snap->graph_sizes ? static_cast<size_t>(snap->graph_sizes[gi]) : 0u,
                prefix + "_snap_graph_" + std::to_string(gi)));
        }

        llvm::Constant *pool_ptrs_c = emit_snap_ptrs_gv(pool_gvs, prefix + "_snap_pool_ptrs");
        llvm::Constant *pool_sizes_c = emit_snap_bytes_gv(
            snap->pool_sizes, static_cast<size_t>(snap->pool_count) * sizeof(uint64_t),
            prefix + "_snap_pool_sizes");
        llvm::Constant *graph_ptrs_c = emit_snap_ptrs_gv(graph_gvs, prefix + "_snap_graph_ptrs");
        llvm::Constant *graph_sizes_c = emit_snap_bytes_gv(
            snap->graph_sizes, static_cast<size_t>(snap->graph_count) * sizeof(uint64_t),
            prefix + "_snap_graph_sizes");
        llvm::Constant *graph_cbeg_c = emit_snap_bytes_gv(
            snap->graph_callable_begins, static_cast<size_t>(snap->graph_count) * sizeof(uint32_t),
            prefix + "_snap_graph_cbeg");
        llvm::Constant *graph_ccnt_c = emit_snap_bytes_gv(
            snap->graph_callable_counts, static_cast<size_t>(snap->graph_count) * sizeof(uint32_t),
            prefix + "_snap_graph_ccnt");
        llvm::Constant *code_blob_c = emit_snap_bytes_gv(
            snap->code_blob, static_cast<size_t>(snap->code_blob_size),
            prefix + "_snap_code");
        llvm::Constant *strings_blob_c = emit_snap_bytes_gv(
            snap->strings_blob, static_cast<size_t>(snap->strings_blob_size),
            prefix + "_snap_strings");
        llvm::Constant *snap_mods_c = emit_snap_bytes_gv(
            snap->modules, static_cast<size_t>(snap->module_count) * sizeof(rxvm_forge_snap_module),
            prefix + "_snap_mods");
        llvm::Constant *snap_procs_c = emit_snap_bytes_gv(
            snap->procs, static_cast<size_t>(snap->proc_count) * sizeof(rxvm_forge_snap_proc),
            prefix + "_snap_procs");
        llvm::Constant *snap_globs_c = emit_snap_bytes_gv(
            snap->globals, static_cast<size_t>(snap->global_count) * sizeof(rxvm_forge_snap_global),
            prefix + "_snap_globals");
        llvm::Constant *snap_calls_c = emit_snap_bytes_gv(
            snap->callables, static_cast<size_t>(snap->callable_count) * sizeof(rxvm_forge_snap_callable),
            prefix + "_snap_callables");
        llvm::Constant *snap_nats_c = emit_snap_bytes_gv(
            snap->native_import_sym_offs,
            static_cast<size_t>(snap->native_import_count) * sizeof(uint32_t),
            prefix + "_snap_native_syms");

        auto *snap_ty = llvm::StructType::get(
            *ctx,
            {i32, i32, i32, i32, i32, i32, i32, i32, i32, i32,
             i64, i64,
             ptr, ptr, ptr, ptr, ptr, ptr, ptr, ptr, ptr, ptr, ptr, ptr, ptr});
        auto *snap_init = llvm::ConstantStruct::get(
            snap_ty,
            {llvm::ConstantInt::get(i32, snap->module_count),
             llvm::ConstantInt::get(i32, snap->pool_count),
             llvm::ConstantInt::get(i32, snap->graph_count),
             llvm::ConstantInt::get(i32, snap->proc_count),
             llvm::ConstantInt::get(i32, snap->global_count),
             llvm::ConstantInt::get(i32, snap->callable_count),
             llvm::ConstantInt::get(i32, snap->native_import_count),
             llvm::ConstantInt::get(i32, snap->flags),
             llvm::ConstantInt::get(i32, static_cast<uint32_t>(snap->main_mod_idx)),
             llvm::ConstantInt::get(i32, static_cast<uint32_t>(snap->main_proc_idx)),
             llvm::ConstantInt::get(i64, snap->code_blob_size),
             llvm::ConstantInt::get(i64, snap->strings_blob_size),
             pool_ptrs_c,
             pool_sizes_c,
             graph_ptrs_c,
             graph_sizes_c,
             graph_cbeg_c,
             graph_ccnt_c,
             code_blob_c,
             strings_blob_c,
             snap_mods_c,
             snap_procs_c,
             snap_globs_c,
             snap_calls_c,
             snap_nats_c});
        auto *snap_gv = new llvm::GlobalVariable(
            *mod, snap_ty, true, llvm::GlobalValue::InternalLinkage,
            snap_init, prefix + "_snap");
        snap_gv->setAlignment(llvm::Align(8));
        snap_ptr_const = snap_gv;
    }

    const unsigned ptr_bits = (batch.layout->ptr_size ? batch.layout->ptr_size : 8u) * 8u;
    auto *word_ty = llvm::IntegerType::get(*ctx, ptr_bits);
    auto *pkg_ty = llvm::StructType::get(*ctx, {ptr, ptr, ptr, ptr, ptr, word_ty, ptr});
    auto *pkg_init = llvm::ConstantStruct::get(
        pkg_ty, {hdr_gv, mods_gv, procs_gv, fns_gv, rxbin_ptr_const,
                 llvm::ConstantInt::get(word_ty, rxbin_len), snap_ptr_const});
    auto *pkg_gv = new llvm::GlobalVariable(
        *mod, pkg_ty, true, llvm::GlobalValue::ExternalLinkage,
        pkg_init, req->package_symbol);
    pkg_gv->setVisibility(llvm::GlobalValue::DefaultVisibility);
    pkg_gv->setAlignment(llvm::Align(batch.layout->ptr_size ? batch.layout->ptr_size : 8u));

    if (req->emit_main_entry) {
        auto *i32 = llvm::Type::getInt32Ty(*ctx);
        std::vector<llvm::Constant *> all_pkgs;
        all_pkgs.reserve(1u + req->extra_pkg_count);
        all_pkgs.push_back(pkg_gv);
        for (uint32_t k = 0; k < req->extra_pkg_count; ++k) {
            if (!req->extra_pkg_symbols || !req->extra_pkg_symbols[k] ||
                !*req->extra_pkg_symbols[k]) {
                return 0;
            }
            llvm::GlobalVariable *ext_gv = mod->getNamedGlobal(req->extra_pkg_symbols[k]);
            if (!ext_gv) {
                ext_gv = new llvm::GlobalVariable(
                    *mod, pkg_ty, true, llvm::GlobalValue::ExternalLinkage,
                    nullptr, req->extra_pkg_symbols[k]);
                ext_gv->setAlignment(
                    llvm::Align(batch.layout->ptr_size ? batch.layout->ptr_size : 8u));
            }
            all_pkgs.push_back(ext_gv);
        }
        auto *pkgs_arr_ty = llvm::ArrayType::get(ptr, all_pkgs.size());
        auto *pkgs_init = llvm::ConstantArray::get(pkgs_arr_ty, all_pkgs);
        auto *pkgs_gv = new llvm::GlobalVariable(
            *mod, pkgs_arr_ty, true, llvm::GlobalValue::InternalLinkage,
            pkgs_init, prefix + "_entry_pkgs");
        pkgs_gv->setAlignment(llvm::Align(batch.layout->ptr_size ? batch.layout->ptr_size : 8u));

        const char *main_sym = (req->target_kind == RXVM_FORGE_TARGET_WASM32)
            ? "__main_argc_argv"
            : "main";
        auto *main_fty = llvm::FunctionType::get(i32, {i32, ptr}, false);
        auto *main_fn = llvm::Function::Create(
            main_fty, llvm::GlobalValue::ExternalLinkage, main_sym, *mod);
        main_fn->setVisibility(llvm::GlobalValue::DefaultVisibility);
        if (sanitize_address) {
            main_fn->addFnAttr(llvm::Attribute::SanitizeAddress);
        }

        auto *entry_fty = llvm::FunctionType::get(i32, {i32, ptr, i32, ptr}, false);
        auto entry_callee = mod->getOrInsertFunction("rxvm_forge_entry_main", entry_fty);

        llvm::IRBuilder<> main_ir(*ctx);
        auto *main_bb = llvm::BasicBlock::Create(*ctx, "entry", main_fn);
        main_ir.SetInsertPoint(main_bb);
        auto *rc_val = main_ir.CreateCall(
            entry_callee,
            {main_fn->getArg(0),
             main_fn->getArg(1),
             llvm::ConstantInt::get(i32, static_cast<uint32_t>(all_pkgs.size())),
             pkgs_gv});
        main_ir.CreateRet(rc_val);
    }

    if (llvm::verifyModule(*mod, &llvm::errs())) {
        return 0;
    }

    int eff_opt = batch.opt_level;
    if (has_huge_proc && eff_opt > 1) eff_opt = 1;
    if (sanitize_address && std::strlen(RXVM_JIT_HOST_ASAN_IR_CC) > 0) {
        return compile_ir_with_host_asan_cc(*mod, req->output_object_path, eff_opt) ? 1 : 0;
    }
    if (!optimize_auto_module(*mod, tm.get(), eff_opt, sanitize_address)) {
        return 0;
    }
    if (sanitize_address && !verify_module_asan_version_guard(*mod)) {
        return 0;
    }

    llvm::orc::SimpleCompiler compiler(*tm);
    std::unique_ptr<llvm::MemoryBuffer> obj_buf =
        unwrap_compiled_obj(compiler(*mod), "ERROR: rxforge object codegen failed: ");
    if (!obj_buf || obj_buf->getBufferSize() == 0) {
        llvm::errs() << "ERROR: rxforge produced empty object buffer for '"
                     << req->output_object_path << "'\n";
        return 0;
    }
    std::string write_err;
    if (!write_object_file_atomic(req->output_object_path, obj_buf->getBuffer(), &write_err)) {
        llvm::errs() << "ERROR: rxforge failed writing '" << req->output_object_path
                     << "': " << write_err << '\n';
        return 0;
    }
    if (req->target_kind == RXVM_FORGE_TARGET_NATIVE && std::getenv("CREXX_QA_FORGE_CPU") &&
        tm->getTargetCPU() == "x86-64" && tm->getTargetFeatureString().empty()) {
        llvm::errs() << "CREXX_QA_FORGE_CPU=x86-64\n";
    }
    return 1;
}

int write_static_archive_impl(const char *archive_path,
                              uint32_t member_count,
                              const char *const *object_paths,
                              uint32_t target_kind) {
    if (!archive_path || !*archive_path || member_count == 0u || !object_paths) {
        llvm::errs() << "ERROR: rxforge invalid archive write request\n";
        return 0;
    }
    llvm::SmallString<256> parent_dir(archive_path);
    llvm::sys::path::remove_filename(parent_dir);
    if (!parent_dir.empty()) {
        if (std::error_code dir_ec = llvm::sys::fs::create_directories(parent_dir)) {
            llvm::errs() << "ERROR: rxforge archive directory creation failed for '"
                         << parent_dir << "': " << dir_ec.message() << '\n';
            return 0;
        }
    }

    std::vector<llvm::NewArchiveMember> members;
    members.reserve(member_count);
    for (uint32_t i = 0; i < member_count; ++i) {
        if (!object_paths[i] || !*object_paths[i]) return 0;
        auto m_exp = llvm::NewArchiveMember::getFile(object_paths[i], /*Deterministic=*/true);
        if (!m_exp) {
            llvm::errs() << "ERROR: rxforge failed reading archive member '"
                         << object_paths[i] << "': "
                         << llvm::toString(m_exp.takeError()) << '\n';
            return 0;
        }
        m_exp->MemberName = llvm::sys::path::filename(m_exp->MemberName);
        members.push_back(std::move(*m_exp));
    }

    llvm::object::Archive::Kind kind = (target_kind == RXVM_FORGE_TARGET_WASM32)
        ? llvm::object::Archive::K_GNU
        : members[0].detectKindFromObject();

    llvm::SmallString<256> tmp_arc;
    int fd = -1;
    if (std::error_code tmp_ec =
            llvm::sys::fs::createUniqueFile(llvm::Twine(archive_path) + ".tmp%%%%%%", fd, tmp_arc)) {
        llvm::errs() << "ERROR: rxforge temporary archive creation near '"
                     << archive_path << "' failed: " << tmp_ec.message() << '\n';
        return 0;
    }
    {
        llvm::raw_fd_ostream close_fd(fd, /*shouldClose=*/true);
    }

#if LLVM_VERSION_MAJOR >= 18
    llvm::Error err = llvm::writeArchive(
        tmp_arc, members, llvm::SymtabWritingMode::NormalSymtab,
        kind, /*Deterministic=*/true, /*Thin=*/false);
#else
    llvm::Error err = llvm::writeArchive(
        tmp_arc, members, /*WriteSymtab=*/true,
        kind, /*Deterministic=*/true, /*Thin=*/false);
#endif
    if (err) {
        llvm::errs() << "ERROR: rxforge archive write failed: "
                     << llvm::toString(std::move(err)) << "\n";
        (void)llvm::sys::fs::remove(tmp_arc);
        return 0;
    }
    if (std::error_code ren_ec = llvm::sys::fs::rename(tmp_arc, archive_path)) {
        llvm::errs() << "ERROR: rxforge renaming temporary archive to '"
                     << archive_path << "' failed: " << ren_ec.message() << '\n';
        (void)llvm::sys::fs::remove(tmp_arc);
        return 0;
    }
    return 1;
}
