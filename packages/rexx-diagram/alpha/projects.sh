# Sourced by the launcher. The logged-in user owns these copies.
# Never initialise over a project or replace an edited skill.
case "$command" in
    init)
        [ "$#" -eq 1 ] || { [ "$#" -eq 3 ] && [ "$2" = --example ]; } || usage_error
        [ -n "$1" ] || usage_error
        destination=$(absolute_path "$1")
        starter=${3-Referral}
        case "$starter" in
            Referral|Shop|Booking|Graph-proofs|Palette|Clinic) ;;
            *) fail "unknown starter $starter. See capabilities for available starters" ;;
        esac
        source=$bundle/$starter
        ;;
    skills)
        [ "$#" -eq 3 ] && [ "$1" = install ] && [ "$2" = --host ] || usage_error
        [ -n "${HOME:-}" ] || fail 'set HOME before installing a personal skill'
        case "$3" in
            codex) skills=$HOME/.agents/skills ;;
            antigravity) skills=$HOME/.gemini/config/skills ;;
            *) fail 'choose codex or antigravity' ;;
        esac
        mkdir -p "$skills"
        destination=$skills/crexx-diagram-alpha
        source=$bundle/Referral/.agents/skills/crexx-diagram-alpha
        ;;
esac
[ -s "$source/SKILL.md" ] || [ -s "$source/README.md" ] || fail "missing starter or skill: $source"
while [ "$destination" != / ] && [ "${destination%/}" != "$destination" ]; do destination=${destination%/}; done
require_new_path "$destination"
# Prepare beside the destination. No overlays or per-machine paths in projects.
parent=$(dirname "$destination")
stage=$(mktemp -d "$parent/.crexx-init.XXXXXXXX")
publication_lock=
clean_project() {
    if [ -n "$publication_lock" ]; then rmdir "$publication_lock"; fi
    if [ -d "$stage" ]; then find "$stage" -depth -delete; fi
}
trap clean_project EXIT
trap 'exit 1' HUP INT TERM
cp -R "$source/." "$stage/"
if [ "$command" = init ]; then
    mkdir "$stage/.crexx-diagram"
    printf '%s\n' '{"version":1}' >"$stage/.crexx-diagram/project.json"
    # The installation starters can use their sibling runtime. Project copies
    # use the published command and move freely with their model imports.
    if [ "$(uname -s)" = Darwin ]; then
        find "$stage" -type f -name '*.md' -exec sed -i '' 's@\.\./bin/crexx-diagram@crexx-diagram@g' {} +
    else
        find "$stage" -type f -name '*.md' -exec sed -i 's@\.\./bin/crexx-diagram@crexx-diagram@g' {} +
    fi
fi
publish "$stage" "$destination"
printf 'Created %s\n' "$destination"
