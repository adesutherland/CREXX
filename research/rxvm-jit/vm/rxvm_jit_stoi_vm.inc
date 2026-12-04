/* Parse only a plain signed ASCII integer from the counted payload. Other
 * spellings and all errors are handled by the ordinary STOI instruction. */
RX_INLINE int rxvm_jit_stoi_ascii(const char *bytes, size_t length, rxinteger *out) {
    if (!bytes || !length || length > 20) return 0;
    const int negative = bytes[0] == '-';
    if (negative || bytes[0] == '+') {
        ++bytes;
        --length;
    }
    if (!length || length > 19) return 0;

    /* Even nineteen decimal digits fit in uint64_t. Apply the signed range
     * check once, after validating every byte of the payload. */
    uint64_t magnitude = 0;
    const char *end = bytes + length;
    for (; bytes != end; ++bytes) {
        const unsigned digit = (unsigned)(unsigned char)*bytes - (unsigned)'0';
        if (digit > 9) return 0;
        magnitude = magnitude * 10 + digit;
    }
    if (negative && magnitude == (uint64_t)RXINTEGER_MAX + 1) {
        *out = RXINTEGER_MIN;
        return 1;
    }
    if (magnitude > (uint64_t)RXINTEGER_MAX) return 0;
    *out = negative ? -(rxinteger)magnitude : (rxinteger)magnitude;
    return 1;
}

RX_INLINE int rxvm_jit_general_fast_stoi(void *opaque, size_t pc, int opcode) {
    rxvm_jit_general_run *run = opaque;
    RXVM_JIT_VIRTUAL_HELPER(run, opcode, pc)
    rxvm_jit_general_select_helper_frame(run);
    const bin_code *instruction = run->image + pc;
    const int in_place = opcode == OP_STOI_REG;
    value *destination = RXVM_JIT_GENERAL_VALUE(1);
    const value *source = in_place ? destination : RXVM_JIT_GENERAL_VALUE(2);
    /* STOI writes only the integer component, even across a shared binding. */
    if (destination && source && rxvm_jit_stoi_ascii(source->string_value,
                                                     source->string_length,
                                                     &destination->int_value))
        return RXVM_JIT_GENERAL_HELPER_RETIRED;
    return in_place ? rxvm_jit_general_STOI_REG(opaque, pc)
                    : rxvm_jit_general_STOI_REG_REG(opaque, pc);
}

static int rxvm_jit_general_fast_STOI_REG(void *opaque, size_t pc) {
    return rxvm_jit_general_fast_stoi(opaque, pc, OP_STOI_REG);
}

static int rxvm_jit_general_fast_STOI_REG_REG(void *opaque, size_t pc) {
    return rxvm_jit_general_fast_stoi(opaque, pc, OP_STOI_REG_REG);
}
