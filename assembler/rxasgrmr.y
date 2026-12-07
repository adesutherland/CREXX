/*
 * cREXX License (MIT)
 *
 * Copyright (c) 2020-2026 Adrian Sutherland, Peter Jacob, René Jansen
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

// REXX Assembler
// Grammar / Parser

%token_type { Assembler_Token* }
%default_type { Assembler_Token* }
%name Rxasm

%include {
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include "rxas.h"
#include "rxasassm.h"
}

%code {
    const char* rxas_tpn(int type) {
        return yyTokenName[type];
    }
}

%extra_argument { Assembler_Context *context }

%parse_failure {
    rxaserrf(context, 0, 0, 1, "Error unexpected parse failure (1)");
}

%start_symbol program

%nonassoc ERROR.

%wildcard ANYTHING.

// Program Structure
program ::= headers functions EOS.
program ::= functions EOS.
program ::= headers EOS.

// Program error messages
program ::= ANYTHING(T) NEWLINE EOS. { rxaserat(context, T, "Error unexpected parse failure (2)"); }
program ::= headers ANYTHING(T) NEWLINE EOS. { rxaserat(context, T, "Error unexpected parse failure after headers");  }

// Header directives
headers ::= header.
headers ::= headers header.
header ::= globals.
header ::= global_reg.
header ::= global_meta.
header ::= task_directive.
header ::= const_alias.
header ::= NEWLINE.

// Header error messages
header ::= KW_JTABLE(T) error NEWLINE. {rxaserat(context, T, "Jump tables can only be declared inside a procedure");}
header ::= KW_JCASE(T) error NEWLINE. {rxaserat(context, T, "Jump table cases can only be declared inside a procedure");}
header ::= KW_LINE(T) error NEWLINE. {rxaserat(context, T, "Source line directives can only be declared inside a procedure");}
header ::= KW_TASK(T) error NEWLINE. {rxaseaft(context, T, "Expecting {string} [procedure|method|factory]");}
header ::= ANYTHING(T) error NEWLINE. {rxaserat(context, T, "Invalid header directive");}

// Global directive
globals ::= KW_GLOBALS EQUAL INT(G) NEWLINE. {rxassetg(context,G);}
globals ::= KW_GLOBALS(T) error NEWLINE. {rxaseaft(context, T, "Expecting \"={integer}\"");}

// Global register directive
global_reg ::= GREG(R) KW_EXPOSE EQUAL ID(I) NEWLINE. {rxasexre(context,R,I);}
global_reg ::= AREG(R) KW_EXPOSE error NEWLINE. {rxaserat(context, R, "Can only expose global registers");}
global_reg ::= RREG(R) KW_EXPOSE error NEWLINE. {rxaserat(context, R, "Can only expose global registers");}
global_reg ::= GREG(T) error NEWLINE. {rxaseaft(context, T, "Expecting \".expose={id}\"");}
global_reg ::= GREG KW_EXPOSE(T) error NEWLINE. {rxaseaft(context, T, "Expecting \"={id}\"");}

// Global metadata
global_meta ::= KW_META STRING EQUAL STRING STRING reg(E) NEWLINE. {rxaserat(context, E, "Cannot set register metadata here");}
global_meta ::= KW_META STRING(V) EQUAL STRING(OP) STRING(T) FUNC(F) STRING(A) NEWLINE. {rxasqmfu(context,V,OP,T,F,A);}
global_meta ::= KW_META STRING(V) EQUAL STRING(OP) NEWLINE. {rxasqmil(context,V,OP,0);}
global_meta ::= KW_META STRING(V) EQUAL STRING(OP) STRING(P) NEWLINE. {rxasqmil(context,V,OP,P);}
global_meta ::= KW_META STRING(V) EQUAL STRING(OP) HEX(P) NEWLINE. {rxasqmil(context,V,OP,P);}
global_meta ::= KW_META STRING(V) EQUAL STRING(OP) STRING(T) KW_CLASS NEWLINE. {rxasqmclss(context,V,OP,T);}
global_meta ::= KW_META STRING(V) EQUAL STRING(OP) STRING(T) KW_ATTR INT(R) NEWLINE. {rxasqmattr(context,V,OP,T,R);}
global_meta ::= KW_META STRING(V) EQUAL STRING(OP) STRING(T) KW_INTERFACE NEWLINE. {rxasqmintf(context,V,OP,T);}
global_meta ::= KW_META STRING(V) EQUAL STRING(I) KW_IMPLEMENTS NEWLINE. {rxasqmimpl(context,V,I);}
global_meta ::= KW_META STRING(O) EQUAL STRING(K) STRING(M) STRING(T) STRING(A) KW_MEMBER NEWLINE. {rxasqmmemb(context,O,K,M,T,A);}
global_meta ::= KW_META STRING(E) NEWLINE. {rxaserat(context, E, "Cannot clear metadata here");}
global_meta ::= KW_META STRING(E) EQUAL STRING STRING STRING NEWLINE. {rxaserat(context, E, "Cannot set constant metadata here");}
global_meta ::= KW_META(T) error NEWLINE. {rxaseaft(context, T, "Expecting {string} = {meta definition}");}

// Constant aliases
const_alias ::= KW_CONST ID(N) ID(K) HEX(V) NEWLINE. {rxasconst(context,N,K,V);}
const_alias ::= KW_CONST ID(N) ID(K) STRING(V) NEWLINE. {rxasconst(context,N,K,V);}
const_alias ::= KW_CONST(T) error NEWLINE. {rxaseaft(context, T, "Expecting {id} binary {hex}, {id} string {string} or {id} task {string}");}

// Task target declarations
task_directive ::= KW_TASK STRING(S) NEWLINE. {rxasqmtask(context,S,0);}
task_directive ::= KW_TASK STRING(S) task_kind(K) NEWLINE. {rxasqmtask(context,S,K);}
task_directive ::= KW_TASK STRING(S) COMMA task_kind(K) NEWLINE. {rxasqmtask(context,S,K);}
task_kind(K) ::= ID(T). {K=T;}
task_kind(K) ::= STRING(T). {K=T;}
task_kind(K) ::= INT(T). {K=T;}

// Function list and Declarations and Definitions
functions ::= function.
functions ::= functions function.
function ::= functionDefinition NEWLINE instructions.
function ::= functionDeclaration NEWLINE decl_instructions.
function ::= functionDeclaration NEWLINE.
function ::= FUNC(T) error NEWLINE. {rxaseaft(context, T, "Expecting .locals or .expose");}
functionDefinition ::= FUNC(F) KW_LOCALS EQUAL INT(I). {rxasproc(context,F,I);}
functionDefinition ::= FUNC(F) KW_LOCALS EQUAL INT(I) KW_EXPOSE EQUAL ID(D). {rxasexpc(context,F,I,D);}
functionDefinition ::= FUNC(F) KW_LOCALS EQUAL INT(I) KW_ENTRY EQUAL ID(E). {rxasproc(context,F,I); rxasentry(context,E);}
functionDefinition ::= FUNC(F) KW_LOCALS EQUAL INT(I) KW_EXPOSE EQUAL ID(D) KW_ENTRY EQUAL ID(E). {rxasexpc(context,F,I,D); rxasentry(context,E);}
functionDeclaration ::= FUNC(F) KW_EXPOSE EQUAL ID(I). {rxasdecl(context,F,I);}

// Function Declaration error messages
functionDeclaration ::= FUNC KW_EXPOSE(T) error NEWLINE.
                        {rxaseaft(context, T, "Expecting \"={id}\"");}
functionDeclaration ::= FUNC KW_EXPOSE EQUAL ID ANYTHING(T) error NEWLINE.
                        {rxaserat(context, T, "Expecting {newline}");}

// Function Definition error messages
functionDefinition ::= FUNC KW_LOCALS(T) error NEWLINE.
                        {rxaseaft(context, T, "Expecting \"={int}\"");}
functionDefinition ::= FUNC KW_LOCALS EQUAL INT ANYTHING(T) error NEWLINE.
                        {rxaserat(context, T, "Expecting {newline}, .expose or .entry");}
functionDefinition ::= FUNC KW_LOCALS EQUAL INT KW_EXPOSE(T) error NEWLINE.
                        {rxaseaft(context, T, "Expecting \"={id}\"");}
functionDefinition ::= FUNC KW_LOCALS EQUAL INT KW_ENTRY(T) error NEWLINE.
                        {rxaseaft(context,T,"Expecting =program-default on main");}

// Instructions in a function/procedure
instructions ::= instruction.
instructions ::= instructions instruction.
instruction ::= instr NEWLINE.
instruction ::= LABEL(L). {rxasqlbl(context,L); context->last_label_token = L;}
instruction ::= KW_JTABLE ID(T) NEWLINE. {rxasjtab(context,T,0);}
instruction ::= KW_JTABLE ID(T) ID(A) NEWLINE. {rxasjtab(context,T,A);}
instruction ::= KW_JCASE(J) ID(T) jcase_literal(V) NEWLINE. {rxasjcase_after_label(context,J,T,V);}
instruction ::= KW_SRCSTEP INT(ST) INT(CL) INT(FL) STRING(F) INT(L) INT(SC) INT(EC) STRING(S) NEWLINE.
                {rxasqmstp(context, ST, CL, FL, F, L, SC, EC, S);}
instruction ::= KW_LINE INT(L) NEWLINE. {rxasqmline(context,L,0);}
instruction ::= KW_LINE INT(L) STRING(F) NEWLINE. {rxasqmline(context,L,F);}
instruction ::= KW_LINE INT(L) COMMA STRING(F) NEWLINE. {rxasqmline(context,L,F);}
instruction ::= task_directive.
instruction ::= const_alias.
instruction ::= KW_TRACEEVENT STRING(K) INT(M) STRING(VS) STRING(VT) STRING(RT) INT(VR) INT(ST) INT(CL) INT(FL) STRING(SYM) STRING(RN) NEWLINE.
                {rxasqmte(context, K, M, VS, VT, RT, VR, ST, CL, FL, SYM, RN);}
instruction ::= KW_INLINEFRAME INT(I) INT(P) STRING(M) STRING(N) INT(S) NEWLINE.
                {rxasqmifr(context,I,P,M,N,S);}
instruction ::= KW_INLINEMAP ID(B) COMMA ID(E) COMMA INT(I) NEWLINE.
                {rxasqmimp(context,B,E,I);}
instruction ::= KW_INLINEREGION INT(I) COMMA INT(P) NEWLINE.
                {rxasqmirg(context,I,P);}
instruction ::= KW_INLINERANGE ID(B) COMMA ID(E) COMMA INT(I) NEWLINE.
                {rxasqmira(context,B,E,I);}
instruction ::= KW_INLINEEXIT INT(I) COMMA ID(B) COMMA ID(E) COMMA INT(O) COMMA STRING(K) COMMA inline_exit_operand(V) NEWLINE.
                {rxasqmiext(context,I,B,E,O,K,V,0);}
instruction ::= KW_INLINEEXIT INT(I) COMMA ID(B) COMMA ID(E) COMMA INT(O) COMMA STRING(K) COMMA reg(V) COMMA reg(W) NEWLINE.
                {rxasqmiext(context,I,B,E,O,K,V,W);}
inline_exit_operand(V) ::= INT(I). {V=I;}
inline_exit_operand(V) ::= reg(R). {V=R;}
instruction ::= KW_INLINEDPRIVATE RREG(R) COMMA STRING(M) COMMA GREG(G) NEWLINE.
                {rxasqminp(context,R,M,G);}
instruction ::= KW_META STRING(V) EQUAL STRING(OP) STRING(T) reg(R) NEWLINE. {rxasqmre(context,V,OP,T,R);}
instruction ::= KW_META STRING(V) EQUAL STRING(OP) STRING(T) FUNC(F) STRING(A) NEWLINE. {rxasqmfu(context,V,OP,T,F,A);}
instruction ::= KW_META STRING(V) EQUAL STRING(OP) NEWLINE. {rxasqmil(context,V,OP,0);}
instruction ::= KW_META STRING(V) EQUAL STRING(OP) STRING(P) NEWLINE. {rxasqmil(context,V,OP,P);}
instruction ::= KW_META STRING(V) EQUAL STRING(OP) HEX(P) NEWLINE. {rxasqmil(context,V,OP,P);}
instruction ::= KW_META STRING(V) EQUAL STRING(OP) STRING(T) STRING(C) NEWLINE. {rxasqmct(context,V,OP,T,C);}
instruction ::= KW_META STRING(V) EQUAL STRING(OP) STRING(T) KW_CLASS NEWLINE. {rxasqmclss(context,V,OP,T);}
instruction ::= KW_META STRING(V) EQUAL STRING(OP) STRING(T) KW_ATTR INT(R) NEWLINE. {rxasqmattr(context,V,OP,T,R);}
instruction ::= KW_META STRING(V) EQUAL STRING(OP) STRING(T) KW_INTERFACE NEWLINE. {rxasqmintf(context,V,OP,T);}
instruction ::= KW_META STRING(V) EQUAL STRING(I) KW_IMPLEMENTS NEWLINE. {rxasqmimpl(context,V,I);}
instruction ::= KW_META STRING(O) EQUAL STRING(K) STRING(M) STRING(T) STRING(A) KW_MEMBER NEWLINE. {rxasqmmemb(context,O,K,M,T,A);}
instruction ::= KW_META STRING(V) NEWLINE. {rxasqmcl(context,V);}
instruction ::= NEWLINE.

// Instruction error messages
instruction ::= KW_META(T) error NEWLINE. {rxaseaft(context, T, "Expecting {string} = {meta definition}");}
instruction ::= ANYTHING(T) error NEWLINE. {rxaserat(context, T, "Invalid label, opcode or directive");}
instruction ::= KW_JTABLE(T) error NEWLINE. {rxaseaft(context, T, "Expecting {id} [auto|linear|openhash|acph]");}
instruction ::= KW_JCASE(T) error NEWLINE. {rxaserat(context, T, ".jcase must decorate a same-line label");}
instruction ::= KW_SRCSTEP(T) error NEWLINE. {rxaserat(context, T, "Expecting .srcstep {step} {clause} {flags} \"{file}\" {line} {start-col} {end-col} \"{source line}\"");}
instruction ::= KW_LINE(T) error NEWLINE. {rxaserat(context, T, "Expecting .line {line} [\"{file}\"]");}
instruction ::= KW_TASK(T) error NEWLINE. {rxaseaft(context, T, "Expecting {string} [procedure|method|factory]");}
instruction ::= KW_TRACEEVENT(T) error NEWLINE. {rxaserat(context, T, "Expecting .traceevent \"{kind}\" {mode-mask} \"{value-source}\" \"{value-type}\" \"{register-type}\" {value-ref} {source-step} {clause} {flags} \"{symbol}\" \"{resolved-name}\"");}
instruction ::= KW_INLINEDPRIVATE(T) error NEWLINE. {rxaserat(context,T,"Expecting .inlinedprivate rK,\"exact-provider\",gN before procedure code");}
instruction ::= KW_INLINEFRAME(T) error NEWLINE. {rxaserat(context,T,"Expecting .inlineframe {id} {parent} \"{module}\" \"{procedure}\" {source-step}");}
instruction ::= KW_INLINEMAP(T) error NEWLINE. {rxaserat(context,T,"Expecting .inlinemap {begin-label},{end-label},{frame-id}");}
instruction ::= KW_INLINEREGION(T) error NEWLINE. {rxaserat(context,T,"Expecting .inlineregion {id},{parent}");}
instruction ::= KW_INLINERANGE(T) error NEWLINE. {rxaserat(context,T,"Expecting .inlinerange {begin-label},{end-label},{region-id}");}
instruction ::= KW_INLINEEXIT(T) error NEWLINE. {rxaserat(context,T,"Expecting .inlineexit {region-id},{begin-label},{end-label},{order},\"{action}\",{operand}[,{operand}]");}

// Instructions in a function declaration
decl_instructions ::= decl_instruction.
decl_instructions ::= decl_instructions decl_instruction.
decl_instruction ::= KW_META STRING(V) EQUAL STRING(OP) STRING(T) FUNC(F) STRING(A) NEWLINE. {rxasqmfu(context,V,OP,T,F,A);}
decl_instruction ::= KW_META STRING(V) EQUAL STRING(OP) NEWLINE. {rxasqmil(context,V,OP,0);}
decl_instruction ::= KW_META STRING(V) EQUAL STRING(OP) STRING(P) NEWLINE. {rxasqmil(context,V,OP,P);}
decl_instruction ::= KW_META STRING(V) EQUAL STRING(OP) HEX(P) NEWLINE. {rxasqmil(context,V,OP,P);}
decl_instruction ::= task_directive.
decl_instruction ::= const_alias.
decl_instruction ::= NEWLINE.

// Declaration instruction error messages
decl_instruction ::= ANYTHING(T) error NEWLINE. {rxaserat(context, T, "Invalid label, opcode or directive");}
decl_instruction ::= KW_JTABLE(T) error NEWLINE. {rxaserat(context, T, "Cannot define jump table here");}
decl_instruction ::= KW_JCASE(T) error NEWLINE. {rxaserat(context, T, "Cannot define jump table case here");}
decl_instruction ::= KW_SRCSTEP(T) error NEWLINE. {rxaserat(context, T, "Cannot define source step here");}
decl_instruction ::= KW_LINE(T) error NEWLINE. {rxaserat(context, T, "Cannot define source line here");}
decl_instruction ::= KW_TASK(T) error NEWLINE. {rxaseaft(context, T, "Expecting {string} [procedure|method|factory]");}
decl_instruction ::= KW_TRACEEVENT(T) error NEWLINE. {rxaserat(context, T, "Cannot define trace event here");}
decl_instruction ::= KW_META STRING EQUAL STRING STRING reg(E) NEWLINE. {rxaserat(context, E, "Cannot set register metadata here");}
decl_instruction ::= KW_META STRING(E) NEWLINE. {rxaserat(context, E, "Cannot clear metadata here");}
decl_instruction ::= KW_META STRING(E) EQUAL STRING STRING STRING NEWLINE. {rxaserat(context, E, "Cannot set constant metadata here");}
decl_instruction ::= KW_META(T) error NEWLINE. {rxaseaft(context, T, "Expecting {string} = {meta definition}");}

// operation/instruction
instr ::= ID(IN). {rxasque0(context,IN);}
instr ::= ID(IN) operands(LAST). {rxasque_span(context,IN,LAST);}
operands(LAST) ::= operand(OP). {LAST=OP;}
operands(LAST) ::= operands COMMA operand(OP). {LAST=OP;}

// instr error messages
instr ::= ID ANYTHING(T) error NEWLINE. {rxaserat(context, T, "Expecting {operand} or {newline}");}
instr ::= ID operands ANYTHING(T) error NEWLINE. {rxaserat(context, T, "Expecting comma or newline");}
instr ::= ID operands COMMA(T) error NEWLINE. {rxaseaft(context, T, "Expecting {operand}");}

// Register Types
reg ::= RREG.
reg ::= AREG.
reg ::= GREG.

// Operand Types
operand ::= ID.
operand ::= reg.
operand ::= FUNC.
operand ::= INT.
operand ::= FLOAT.
operand ::= CHAR.
operand ::= STRING.
operand ::= HEX.
operand ::= DECIMAL.

jcase_literal ::= STRING.
jcase_literal ::= HEX.
jcase_literal ::= INT.
