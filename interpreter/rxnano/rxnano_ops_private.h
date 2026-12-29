/*
 * cREXX License (MIT)
 *
 * Compact 6-byte-per-opcode descriptor table & canonical semantic operation IDs
 * shared by rxnano_load.c (transcoding/validation) and rxnano_exec.c (dispatch).
 */

#ifndef CREXX_RXNANO_OPS_PRIVATE_H
#define CREXX_RXNANO_OPS_PRIVATE_H

#include <stdint.h>

#define RXNANO_MAX_OPCODES 566u

/* 4-bit operand kind codes (0..12) */
enum rxnano_op_kind {
    OPK_NONE     = 0,
    OPK_R        = 1,  /* Register index */
    OPK_I        = 2,  /* Signed rxinteger immediate (1, 2, or 4 halfwords) */
    OPK_C        = 3,  /* Unsigned char immediate (0..255) */
    OPK_S        = 4,  /* Compact string literal index in mod->strs[] */
    OPK_D        = 5,  /* Compact decimal literal index in mod->strs[] */
    OPK_F        = 6,  /* Compact float literal index in mod->floats[] (or inline f64 if w=10) */
    OPK_B        = 7,  /* Compact binary literal index in mod->bins[] */
    OPK_P        = 8,  /* Compact procedure index in mod->procs[] */
    OPK_L        = 9,  /* Halfword jump target offset in mod->code[] */
    OPK_GTYPE    = 10, /* RXG8 type ID (OBJTYPE, OBJUNINIT, ISTYPE, CHECKTYPE) */
    OPK_GMEMBER  = 11, /* RXG8 member ID (RESOLVEMETHOD) */
    OPK_GFACTORY = 12  /* RXG8 factory ID (RESOLVEFACTORY) */
};

/* Relational & subop codes */
enum rxnano_cmp_subop {
    SUB_CMP_EQ  = 0,
    SUB_CMP_NE  = 1,
    SUB_CMP_GT  = 2,
    SUB_CMP_GTE = 3,
    SUB_CMP_LT  = 4,
    SUB_CMP_LTE = 5,
    SUB_CMP_RSEQ = 6
};

enum rxnano_alu_subop {
    SUB_ALU_ADD  = 0,
    SUB_ALU_SUB  = 1,
    SUB_ALU_MUL  = 2,
    SUB_ALU_DIV  = 3,
    SUB_ALU_MOD  = 4,
    SUB_ALU_POW  = 5,
    SUB_ALU_IDIV = 6
};

enum rxnano_bit_subop {
    SUB_BIT_AND  = 0,
    SUB_BIT_OR   = 1,
    SUB_BIT_XOR  = 2,
    SUB_BIT_SHL  = 3,
    SUB_BIT_SHR  = 4,
    SUB_BIT_USHR = 5,
    SUB_BIT_NOT  = 6,
    SUB_BIT_SEXT = 7
};

enum rxnano_bmem_subop {
    SUB_BMEM_U8  = 0,
    SUB_BMEM_I8  = 1,
    SUB_BMEM_U16 = 2,
    SUB_BMEM_I16 = 3,
    SUB_BMEM_U32 = 4,
    SUB_BMEM_I32 = 5,
    SUB_BMEM_I64 = 6,
    SUB_BMEM_F32 = 7,
    SUB_BMEM_F64 = 8
};

/* Subop values for SEM_CONV_INPLACE */
enum rxnano_conv_subop {
    CV_BTOI = 0, CV_BTOF, CV_BTOS, CV_BTOD,
    CV_ITOS, CV_FTOS, CV_DTOS,
    CV_ITOF, CV_FTOI, CV_DTOI,
    CV_FTOB, CV_DTOB, CV_ITOB, CV_STOB,
    CV_STOF, CV_STOI, CV_STOD,
    CV_ITOD, CV_FTOD, CV_DTOF,
    CV_STOBIN, CV_BINTOS
};

/* Canonical semantic handler IDs (~145 parameterized semantic handlers covering all 546 opcodes!) */
enum rxnano_sem_op {
    SEM_NOP = 0,          /* INULL, CNOP, INTERRUPT (subop: 0=nop, 1=inull/barrier, 2=unknown_inst) */
    SEM_LOAD,             /* LOAD_REG_INT/FLOAT/STRING/BINARY/DECIMAL/REG, COPY_REG_REG, MOVE_REG_REG */
    SEM_FACET_COPY,       /* ICOPY, FCOPY, SCOPY, DCOPY, BCOPY_2OP */
    SEM_CLEAR,            /* NULL_REG (0), ERASE_REG (1) */
    SEM_IALU,             /* IADD, ISUB, IMULT, IDIV, IMOD, IPOW (checked overflow) */
    SEM_IALUW,            /* IADDW, ISUBW, IMULW (wrapping 64-bit) */
    SEM_IINCDEC,          /* INC_REG, DEC_REG, INC0..2, DEC0..2 */
    SEM_IBIT,             /* IAND, IOR, IXOR, ISHL, ISHR, IUSHR, INOT, ISEXT */
    SEM_ILOGIC,           /* AND, OR, NOT */
    SEM_ICMP,             /* IEQ, INE, IGT, IGTE, ILT, ILTE */
    SEM_IBR_CMP,          /* BEQ, BNE, BGT, BGE, BLT, BLE, IGTBR, ILTBR */
    SEM_BR,               /* BR_ID, BRT, BRF, BRTF */
    SEM_BCT,              /* BCT (0,1), BCTNM (2,3), BCTP (4), BCF (5,6) */
    SEM_FALU,             /* FADD, FSUB, FMULT, FDIV, FIDIV, FMOD, FPOW */
    SEM_FCMP,             /* FEQ..FLTE */
    SEM_FBR_CMP,          /* FGTBR, FLTBR */
    SEM_FEXTR,            /* FEXTR */
    SEM_DALU,             /* DADD, DSUB, DMULT, DDIV, DIDIV, DMOD, DPOW */
    SEM_DCMP,             /* DEQ..DLTE */
    SEM_DBR_CMP,          /* DGTBR, DLTBR, DEQBR */
    SEM_DEXTR,            /* DEXTR */
    SEM_CONV_INPLACE,     /* BTOI, BTOF, BTOS, BTOD, ITOS, FTOS, DTOS, ITOF_1, FTOI, DTOI, FTOB, DTOB, ITOB, STOB, STOF, STOI_1, STOD, ITOD, FTOD, DTOF, STOBIN, BINTOS */
    SEM_CONV_2OP,         /* ITOF_REG_REG, STOI_REG_REG */
    SEM_NUMCTX_SET,       /* SETNUMDGTS, SETNUMFUZ, SETNUMFRM, SETNUMCAS, SETNUMSTD, NUMSCI, NUMENG */
    SEM_NUMCTX_GET,       /* GETNUMDGTS, GETNUMFUZ, GETNUMFRM, GETNUMCAS, GETNUMSTD */
    SEM_SCMP,             /* SEQ, SNE, SGT, SGTE, SLT, SLTE, RSEQ */
    SEM_RCMP,             /* REQ, RNE, RGT, RGTE, RLT, RLTE */
    SEM_SCONCAT,          /* CONCAT (0), SCONCAT (1), APPEND (2), SAPPEND (3), APPENDCHAR (4), CONCCHAR (5) */
    SEM_STRIM,            /* TRIML_2, TRIMR_2, TRIML_3, TRIMR_3, TRUNC_3, SUBSTCUT_2 */
    SEM_SINFO,            /* STRLEN (0), STRCHAR (1), HEXCHAR (2), POSCHAR (3), STRPOS (4), FNDBLNK (5), FNDNBLNK (6), GETBYTE (7) */
    SEM_STRANS,           /* STRLOWER (0), STRUPPER (1), TRANSCHAR (2), DROPCHAR (3), PADSTR (4) */
    SEM_SUBSTRING,        /* SUBSTRING_4 */
    SEM_BINFO,            /* BLEN (0), BINEQ (1), BINNE (2), BCHECKRANGE (3) */
    SEM_BMUT,             /* BRESIZE (0), BCLEAR (1), BFILL (2), SETBYTE (3), BCONCAT (4), BAPPEND (5), BSLICE (6), BUPDATE (7), BCOPY_3 (8), BMOVE (9), BMEMMOVE (10) */
    SEM_BPEEK,            /* BGETU8..BGETF64 */
    SEM_BPOKE,            /* BSETU8..BSETF64 */
    SEM_BPSTR,            /* BGETS (0), BSETS (1), BCMPB (2), BCMPS (3) */
    SEM_BPACKED,          /* PGETI (0), PSETI (1), PGETF (2), PSETF (3) */
    SEM_JTABLE,           /* JUMPS (0), JUMPB (1), JUMPBS (2), JUMPI (3), JUMPR (4), JUMPN (5) */
    SEM_STEM,             /* STEMINIT..STEMVALUEAT (0..8) */
    SEM_LINK,             /* LINK (0), UNLINK (1), ATTRLINK (2), LINKARG_2 (3), LINKARG_3 (4), LINKPARENT (5) */
    SEM_REF,              /* REFMAKE (0), REFCOPY (1), REFLINK (2), REFVALID (3), REFSAME (4), REFEXPIRE (5) */
    SEM_ATTRS_LEN,        /* GETATTRS_2 (0), GETATTRS_3 (1), SETATTRS_1 (2), SETATTRS_2 (3), MINATTRS_1 (4), MINATTRS_2 (5), ATTRINS (6), ATTRDEL (7) */
    SEM_ATTR_TYPED_GET,   /* ATTRGETI (0), ATTRGETF (1), ATTRGETS (2) */
    SEM_ATTR_TYPED_SET,   /* ATTRSETI (0), ATTRSETF (1), ATTRSETS (2) */
    SEM_FLAGS,            /* SETFLAGS_3 (0), SETFLAGS_2 (1), GETFLAGS (2), BRFLAGS (3) */
    SEM_ICHKRNG,          /* ICHKRNG (val, lo, hi) */
    SEM_OOP_TYPE,         /* OBJTYPE (0), OBJUNINIT (1), CHECKINIT (2), ISINIT (3), TYPEOF (4), ISTYPE (5), CHECKTYPE (6) */
    SEM_OOP_RESOLVE,      /* RESOLVEMETHOD (0), RESOLVEFACTORY (1) */
    SEM_CALL_VOID,        /* CALL_FUNC */
    SEM_CALL_FIXED,       /* CALL_REG_FUNC (0 args), CALL1..CALL4 */
    SEM_CALL_COUNTED,     /* CALL_REG_FUNC_REG (0), DCALL_REG_REG_REG (1) */
    SEM_RET,              /* RET (0 = void, 1 = value) */
    SEM_EXIT,             /* EXIT (0 = default 0, 1 = value) */
    SEM_PARSEPLAN,        /* PARSEPLAN_REG_REG_STRING */
    SEM_SAY,              /* SAY (0 = newline, 1 = no newline) */
    SEM_READLINE,         /* READLINE_REG */
    SEM_SYSINFO,          /* TIME (0), MTIME (1), XTIME (2), RXVERS (3), GETENV (4), RXHASH (5) */
    SEM_SIGNAL_RAISE,     /* SIGNAL_S (0), SIGNALT_SR (1), SIGNAL_SS (2), SIGNAL_SR (3), SIGNALT_SSR (4), SIGNAL_R (5), SIGNAL_RR (6), SIGRAISEAT (7) */
    SEM_SIG_POLICY,       /* SIGIGNORE (0), SIGHALT (1), SIGSHALT (2), SIGBR (3), SIGCALL (4), SIGCALLBR (5), SIGTRAP (6), SIGCATCH (7) */
    SEM_SIG_STACK,        /* SIGPUSH (0), SIGPOP (1), SIGPUSHM (2), SIGPOPM (3), SIGCATCHM (4) */
    SEM_BP,               /* BPON_FUNC (0), BPON (1), BPOFF (2) */
    SEM_FIBER,            /* FIBERFORK_REPLY (0), FIBERFORK_SPAWN (1), FIBERPARK (2), FIBERYIELD (3) */
    SEM_FS_IO,            /* FOPEN..FERROR (0..10) */
    SEM_UNSUPPORTED_CAP   /* SOCK*, CHAN*, METALOAD* -> RXSIGNAL_NOT_IMPLEMENTED (12) */
};

/* 6-byte const opcode descriptor (546 x 6 = 3,276 bytes in .rodata / XIP Flash) */
typedef struct rxnano_op_desc {
    uint8_t  sem_op;     /* enum rxnano_sem_op */
    uint8_t  subop;      /* Family sub-operation */
    uint8_t  arity;      /* Number of operands (0 .. 6) */
    uint8_t  kinds12;    /* low nibble = op1 kind, high nibble = op2 kind */
    uint16_t kinds36;    /* nibbles 0..3 = op3, op4, op5, op6 kinds */
} rxnano_op_desc;

extern const rxnano_op_desc rxnano_op_table[RXNANO_MAX_OPCODES];

#if defined(_MSC_VER)
#define NANO_INLINE static __inline
#elif defined(__GNUC__) || defined(__clang__) || (defined(__STDC_VERSION__) && __STDC_VERSION__ >= 199901L)
#define NANO_INLINE static inline
#else
#define NANO_INLINE static
#endif

NANO_INLINE uint8_t rxnano_desc_op_kind(const rxnano_op_desc *d, unsigned int idx) {
    if (idx == 0u) return (uint8_t)(d->kinds12 & 0x0Fu);
    if (idx == 1u) return (uint8_t)((d->kinds12 >> 4u) & 0x0Fu);
    if (idx < 6u)  return (uint8_t)((d->kinds36 >> ((idx - 2u) * 4u)) & 0x0Fu);
    return OPK_NONE;
}

#endif /* CREXX_RXNANO_OPS_PRIVATE_H */
