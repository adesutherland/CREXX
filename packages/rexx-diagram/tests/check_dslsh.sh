#!/bin/bash
# Exercise the build-tree DSLSH endpoint and compare it with the public CLI.
set -euo pipefail
tester_dir=$(cd -- "$(dirname -- "${1:?usage: check_dslsh.sh PARSER_TESTER CREXX_DIAGRAM}")" && pwd)
tester="$tester_dir/${1##*/}"
tool_dir=$(cd -- "$(dirname -- "${2:?usage: check_dslsh.sh PARSER_TESTER CREXX_DIAGRAM}")" && pwd)
tool="$tool_dir/${2##*/}"
package=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
shop="$package/examples/astronomy-shop/shared"
work=$(mktemp -d "${TMPDIR:-/tmp}/crexx-diagram-dslsh.XXXXXXXX")
work=$(cd -- "$work" && pwd -P)
trap 'find "$work" -depth -delete' EXIT
export LC_ALL=C
export PATH="$tool_dir:$PATH"
cd -- "$work"

cp -- "$shop/detail.diagram" original.diagram
cp -- "$shop/shop.model" shop.model
cp -- shop.model original.model
original='show publisher desc="Encodes the completed order"'
description='"Encode la commande café 東京 🔭"'
label='"Order publisher"'
prefix="show publisher desc=$description "
healthy="${prefix}x=111 label=$label"
typo="${prefix}xx=111 label=$label"
unfinished="${healthy%\"}"
[ "$(grep -Fc "$original" original.diagram)" -eq 1 ]
sed "s/$original/$healthy/" original.diagram >detail.diagram
cp -- detail.diagram healthy.diagram
sed "s/$original/$typo/" original.diagram >unknown.diagram
sed "s/$original/$unfinished/" original.diagram >unfinished.diagram

# The protocol counts Unicode codepoints. Removing UTF-8 continuation bytes
# gives an independent count regardless of awk or the host's UTF-8 locale.
characters() {
    printf '%s\n' "$1" | awk '{gsub(/[\200-\277]/, ""); print length($0)}'
}
line_offset() {
    awk -v n="$1" 'NR<n {gsub(/[\200-\277]/,""); offset+=length($0)+1} END {print offset}' detail.diagram
}
line=$(awk '/^show publisher / {print NR; exit}' detail.diagram)
row=$((line - 1))
field=$(characters "$prefix")
close_quote=$(($(characters "$healthy") - 1))
open_quote=$(characters "${prefix}x=111 label=")
start=$(line_offset "$line")
comment_line=$(awk '/^\/\// {print NR; exit}' detail.diagram)
comment=$(sed -n "${comment_line}p" detail.diagram)
comment_start=$(line_offset "$comment_line")
comment_length=$(characters "$comment")
import_line=$(awk '/^use / {print NR; exit}' detail.diagram)
import_start=$(line_offset "$import_line")
first=$((field + 1))
last=$((field + 3))
quote_first=$((open_quote + 1))
quote_last=$((open_quote + 2))
wrong_field='unknown field xx on show. Use x=111'
invalid_quote='close the quoted value and escape literal quotes and backslashes'

{
    printf '%s\n' STATUS DUMP_AST
    printf '%s\n' "INSERT $row $field x" STATUS DUMP_AST "DELETE $row $field 1" STATUS DUMP_AST
    printf '%s\n' "DELETE $row $close_quote 1" STATUS DUMP_AST "INSERT $row $close_quote \"" STATUS DUMP_AST QUIT
} >commands
printf '%s\n' STATUS DUMP_AST QUIT >restart
editor_session() {
    local input=$1 output=$2
    "$tester" -p "${tool##*/}" -s detail.diagram <"$input" >"$output.txt" 2>"$output.err" || {
        tail -20 "$output.txt" "$output.err" >&2
        return 1
    }
}
editor_session commands session
editor_session restart restart

extract_trees() {
    awk -v prefix="$1" -v expected="$2" '
        /^STATUS: / {
            if ($0 != "STATUS: ACTIVE") exit 1
            count++
        }
        /^[[:space:]]*(Node|Message): / {
            if (!count || /INTERNAL_ERROR/) exit 1
            leaves[count]++
            print > (prefix "-" count)
        }
        END {
            if (count != expected) exit 1
            for (i=1; i<=count; i++) if (!leaves[i]) exit 1
        }
    ' "$3"
}
extract_trees live 5 session.txt
extract_trees restarted 1 restart.txt

# DUMP_AST derives whitespace from the editor line store. A physical LF has
# a valid position and length even when the editor displays no text for it.
normalize_tree() {
    sed '/(LEXER_WHITESPACE)/s/, text=".*"$//' "$1"
}
normalize_tree live-1 >initial.tree
for state in live-3 live-5 restarted-1; do
    normalize_tree "$state" >repaired.tree
    cmp -- initial.tree repaired.tree
done
cmp -- detail.diagram healthy.diagram
cmp -- shop.model original.model
cmp -- "$shop/detail.diagram" original.diagram
cmp -- "$shop/shop.model" original.model

"$tool" check "$work/detail.diagram" >cli-valid.txt
grep -Fxq 'Valid shared graph checkout-detail' cli-valid.txt
cli_reject() {
    local file=$1 column=$2 code=$3 message=$4 status
    if "$tool" check "$work/$file" >cli-rejected.txt 2>&1; then
        return 1
    else
        status=$?
    fi
    [ "$status" -eq 1 ]
    grep -Fxq "$work/$file:$line:$column $code $message" cli-rejected.txt || {
        cat cli-rejected.txt >&2
        return 1
    }
}
cli_reject unknown.diagram "$first" UNKNOWN_FIELD "$wrong_field"
cli_reject unfinished.diagram "$quote_first" INVALID_DECLARATION "$invalid_quote"

verify_leaf() {
    local tree=$1 kind=$2 offset=$3 size=$4 severity=$5 text=$6
    awk -v expected="($kind), pos=$offset, len=$size, sev=$severity, text=\"$text\"" '
        index($0, "Node: type=") && index($0, expected) && substr($0, length($0)-length(expected)+1) == expected { found++ }
        END { exit(found != 1) }
    ' "$tree"
}
verify_record() {
    local tree=$1 token kind severity column length skip remaining="$2"
    shift 2
    column=$start
    while [ "$#" -gt 0 ]; do
        kind=$1 token=$2 severity=$3
        shift 3
        skip=${remaining%%"$token"*}
        remaining=${remaining#*"$token"}
        column=$((column + $(characters "$skip")))
        length=$(characters "$token")
        verify_leaf "$tree" "$kind" "$column" "$length" "$severity" "$token"
        column=$((column + length))
    done
}
for state in 1 2 3 4 5; do
    text=$healthy
    name=x
    name_severity=48
    label_kind=LEXER_STRING_LITERAL
    tail=$label
    tail_severity=48
    case "$state" in
        2) text=$typo; name=xx; name_severity=51 ;;
        4) text=$unfinished; label_kind=LEXER_UNKNOWN; tail='"'; tail_severity=51 ;;
    esac
    verify_record "live-$state" "$text" LEXER_KEYWORD show 48 LEXER_IDENTIFIER publisher 48 \
        LEXER_CONSTANT_IDENTIFIER desc 48 LEXER_OPERATOR_ASSIGN = 48 LEXER_STRING_LITERAL "$description" 48 \
        LEXER_CONSTANT_IDENTIFIER "$name" "$name_severity" LEXER_OPERATOR_ASSIGN = 48 LEXER_NUMBER_LITERAL 111 48 \
        LEXER_CONSTANT_IDENTIFIER label 48 LEXER_OPERATOR_ASSIGN = 48 "$label_kind" "$tail" "$tail_severity"
    after=$((start + $(characters "$text") + 1))
    verify_leaf "live-$state" LEXER_KEYWORD "$after" 4 48 show
    verify_leaf "live-$state" LEXER_IDENTIFIER "$((after + 5))" 5 48 kafka
    verify_leaf "live-$state" LEXER_COMMENT "$comment_start" "$comment_length" 48 "$comment"
    verify_leaf "live-$state" LEXER_KEYWORD "$import_start" 3 48 use
    verify_leaf "live-$state" LEXER_STRING_LITERAL "$((import_start + 4))" 12 48 '"shop.model"'
done

for state in live-1 live-3 live-5 restarted-1; do
    if grep -q ', sev=51' "$state"; then exit 1; fi
done
verify_message() {
    local tree=$1 code=$2 column=$3 end=$4 token=$5 repair=$6 message=$7
    [ "$(grep -c ', sev=51' "$tree")" -eq 1 ]
    grep -Fq "Message: {\"code\":\"$code\",\"path\":\"detail.diagram\",\"line\":$line,\"column\":$column,\"end_column\":$end,\"token\":\"$token\"" "$tree"
    grep -Fq "\"repair\":\"$repair\",\"message\":\"$message\"" "$tree"
}
verify_message live-2 UNKNOWN_FIELD "$first" "$last" xx x "$wrong_field"
verify_message live-4 INVALID_DECLARATION "$quote_first" "$quote_last" '\"' '' "$invalid_quote"
printf '%s\n' RXDIAGRAM_DSLSH_OK
