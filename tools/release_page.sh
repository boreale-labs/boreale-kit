#!/usr/bin/env bash
# The page of an app's GitHub release, laid out (release_notes.py): "<app name>
# X.Y.Z" as its title, then the summary, the figures, the commit list folded
# (what users notice, then what contributors do), the screens that changed,
# the install section with the assets' sizes, the build report and the
# contributors. The summary is .github/release-notes/<version>.md, else one a
# language model writes through OpenRouter when OPENROUTER_API_KEY is set
# (summarize_release.py, from the notes and the descriptions of their
# pull requests) when the release has something to highlight,
# else none. The app's own words are in .github/release-notes/ too: install.md,
# the install section, and about.md, what the model is told of the app
# (tools/README.md, "The release page"). With --apply, the release also gets
# a discussion in the RELEASE_DISCUSSION_CATEGORY category (default
# Announcements; "none" for none), and the discussion's post kept the same
# as the page.
#
#   library/boreale-kit/tools/release_page.sh vX.Y.Z [--apply]
#
# Without --apply the new notes are only printed (and written to the job
# summary in Actions). Needs gh (GH_TOKEN, GH_REPO) and, of the app,
# source/app_id.h, .github/release-notes/ and resources/img/emoji/ (a sparse
# checkout of those is enough). The build report is this run when it is release-please's (the release
# job), else the last release-please run started before the release was
# created. A release laid out before is laid out again from its lists (a
# changed summary file, a new layout), keeping its summary when there is no
# file for it: no second call to OpenRouter. The same page is not edited.
# Nothing here fails a release: a part that cannot be had is left out. The
# image of the screens that changed is the one part whose absence is an
# error: it is said as one, and in Actions the step's `screens` output is
# "missing", which the workflows turn into a failed job once all the rest is
# done ("ok": attached; "none": nothing to show). Needs ImageMagick for it.
# A draft gets no discussion and, while that image is missing, no title; a
# locked release (immutable) is not sent the image again.
set -euo pipefail
tag=${1:?usage: release_page.sh vX.Y.Z [--apply]}
apply=${2:-}
version=${tag#v}
repo_url="${GITHUB_SERVER_URL:-https://github.com}/${GH_REPO:?GH_REPO is needed}"
summary_out=${GITHUB_STEP_SUMMARY:-/dev/null}
work=$(mktemp -d)
here=$(cd "$(dirname "$0")" && pwd)
identity=$(python3 "$here/app_identity.py")
{ read -r root; read -r app_name; read -r app_id; } <<< "$identity"
words="$root/.github/release-notes"
screens_zip="$app_id-screens.zip" sheet="$app_id-screens-changed.png"

# A draft is a release still being filled (published later by the app, which
# locks it on a repository with immutable releases); a locked one takes no
# new file and keeps the ones it has.
read -r draft locked <<< "$(gh release view "$tag" --json isDraft,isImmutable --jq '"\(.isDraft) \(.isImmutable)"')"
gh release view "$tag" --json body --jq .body > "$work/notes.md"
# release-please's notes, also out of a page laid out before (a re-run).
python3 "$here/release_notes.py" --version "$version" --repo-url "$repo_url" --raw < "$work/notes.md" > "$work/raw.md"
python3 "$here/release_notes.py" --version "$version" --repo-url "$repo_url" --existing-summary < "$work/notes.md" > "$work/existing.md"

args=()
summary="$words/$version.md"
if [ -f "$summary" ]; then
  args=(--summary "$summary"); how="the hand-written summary (${summary#"$root/"})"
elif [ -s "$work/existing.md" ]; then
  how="the summary already on the page"
elif [ -z "${OPENROUTER_API_KEY:-}" ]; then
  how="no summary (no ${summary#"$root/"}, no OpenRouter key)"
elif [ ! -f "$words/about.md" ]; then
  how="no summary (no ${summary#"$root/"}, and no about.md to tell the model of the app)"
else
  # Exit 3: nothing in the release to highlight (no change a user notices, or
  # the model said so). Not a failure: the page goes on with the lists alone.
  rc=0
  python3 "$here/summarize_release.py" "$version" "$words" "$root/resources/img/emoji" < "$work/raw.md" > "$work/summary.md" || rc=$?
  if [ "$rc" = 0 ]; then
    args=(--summary "$work/summary.md"); how="a summary by ${OPENROUTER_MODEL:-the default model} through OpenRouter"
  elif [ "$rc" = 3 ]; then
    how="no summary (nothing to highlight)"
  else
    echo "::warning title=Release page::no summary: OpenRouter gave none (see the log above)"
    how="no summary (OpenRouter gave none)"
  fi
fi

[ ! -f "$words/install.md" ] || args+=(--install "$words/install.md")
gh release download "$tag" -p compat.json -D "$work" 2>/dev/null && args+=(--compat "$work/compat.json") || true
gh release view "$tag" --json assets > "$work/assets.json" 2>/dev/null && args+=(--assets "$work/assets.json") || true
# The previous release, from the compare link release-please puts in the heading.
prev=$(sed -n '1,/^## /s|.*/compare/\([^/ ]*\)\.\.\..*|\1|p' "$work/notes.md" | head -n 1)
if [ -n "$prev" ] && gh api "repos/$GH_REPO/compare/$prev...$tag" > "$work/compare.json" 2>/dev/null; then
  args+=(--compare "$work/compare.json")
elif [ -z "$prev" ] && gh api "repos/$GH_REPO/contributors" --jq '[.[] | select(.type == "User") | .login]' > "$work/contributors.json" 2>/dev/null; then
  args+=(--contributors "$work/contributors.json")   # a first release: everyone so far
fi
# The screens that look different: this release's <app id>-screens.zip
# (the reference screens of its build, visual_refs.py) against the
# previous release's, a before/after image attached to the release for the
# page's "On screen" section (--apply; else only listed). A release without
# the zip, or a previous one without it: no section.
screens=none
no_sheet() {   # no_sheet <why>
  screens=missing
  echo "::error title=Release page::$tag has no image of the screens that changed: $1"
  echo "❌ **Release page** — no image of the screens that changed: $1" >> "$summary_out"
}
assets=""
if [ -n "$prev" ] && ! assets=$(for t in "$tag" "$prev"; do
     gh release view "$t" --json assets --jq '.assets[].name' || exit 1; done); then
  no_sheet "the assets of $tag and $prev could not be listed"
fi
if [ "$(grep -cxF "$screens_zip" <<< "$assets")" = 2 ]; then
  mkdir -p "$work/now/refs" "$work/before/refs"
  if ! { gh release download "$tag" -p "$screens_zip" -D "$work/now" \
      && gh release download "$prev" -p "$screens_zip" -D "$work/before" \
      && unzip -q "$work/now/$screens_zip" -d "$work/now/refs" \
      && unzip -q "$work/before/$screens_zip" -d "$work/before/refs"; }; then
    no_sheet "the reference screens of $tag and $prev could not be downloaded (see the log above)"
  elif ! python3 "$here/visual_refs.py" diff "$work/before/refs" "$work/now/refs" \
       --json "$work/screens.json" --sheet "$work/$sheet"; then
    no_sheet "the screens could not be compared with $prev's (see the log above)"
  elif [ ! -s "$work/$sheet" ]; then
    args+=(--screens "$work/screens.json")   # not a screen differs: no section
  elif [ "$apply" = --apply ] && [ "$locked" = true ]; then
    if gh release view "$tag" --json assets --jq '.assets[].name' | grep -qxF "$sheet"; then
      screens=ok   # sent before the release was locked
      args+=(--screens "$work/screens.json")
    else
      no_sheet "the release is locked and was published without it: no file can be added"
    fi
  elif [ "$apply" = --apply ] && ! gh release upload "$tag" --clobber "$work/$sheet"; then
    no_sheet "it could not be attached (see the log above)"
  else
    screens=ok
    args+=(--screens "$work/screens.json")
  fi
fi
[ -z "${GITHUB_OUTPUT:-}" ] || echo "screens=$screens" >> "$GITHUB_OUTPUT"
if [ "${GITHUB_WORKFLOW:-}" = release-please ] && [ -n "${GITHUB_RUN_ID:-}" ]; then
  run_url="$repo_url/actions/runs/$GITHUB_RUN_ID"
else
  created=$(gh release view "$tag" --json createdAt --jq .createdAt 2>/dev/null || true)
  run_url=$(gh run list -w release-please.yml -L 100 --json url,createdAt \
    --jq "[.[] | select(.createdAt <= \"$created\")][0].url // empty" 2>/dev/null || true)
fi
[ -z "$run_url" ] || args+=(--run-url "$run_url")
python3 "$here/release_notes.py" --version "$version" --repo-url "$repo_url" "${args[@]}" < "$work/notes.md" > "$work/new.md"

if [ "$apply" != --apply ]; then
  cat "$work/new.md"
  { echo "## $tag laid out, with $how (not published)"; echo; cat "$work/new.md"; } >> "$summary_out"
  exit 0
fi

# The title is what tells the app's publishing step that the page is laid out:
# a draft missing its image keeps its own, so it is not published, and locked,
# without it.
title=(--title "$app_name $version")
if [ "$draft" = true ] && [ "$screens" = missing ]; then title=(); fi
if [ "$draft" != true ] && cmp -s "$work/notes.md" "$work/new.md"; then
  echo "$tag already has this page: nothing to edit."
  echo "ℹ️ **Release page** — $tag already has this page" >> "$summary_out"
else
  gh release edit "$tag" ${title[@]+"${title[@]}"} --notes-file "$work/new.md"
  echo "✅ **Release page** — $tag laid out, with $how" >> "$summary_out"
fi

# The release's discussion: opened from the notes, but GitHub does not
# follow later edits of the release, so its post is kept the same as the
# page here (a GraphQL updateDiscussion; skipped when it already is). Only
# its author can edit it: the app that published the release, whose token is
# DISCUSSION_TOKEN (GITHUB_TOKEN when unset).
discussion=$(gh api "repos/$GH_REPO/releases/tags/$tag" --jq '.discussion_url // empty' 2>/dev/null || true)
category=${RELEASE_DISCUSSION_CATEGORY:-Announcements}
if [ "$draft" = true ]; then
  echo "ℹ️ **Release page** — a draft has no discussion: it is opened when the release is published" >> "$summary_out"
elif [ -z "$discussion" ] && [ "$category" != none ]; then
  if gh release edit "$tag" --discussion-category "$category" > /dev/null; then
    echo "✅ **Release page** — a discussion in $category" >> "$summary_out"
  else
    echo "::warning title=Release page::no discussion: is there a \"$category\" category (RELEASE_DISCUSSION_CATEGORY)?"
  fi
elif [ -n "$discussion" ]; then
  query='query($owner: String!, $repo: String!, $number: Int!) {
    repository(owner: $owner, name: $repo) { discussion(number: $number) { id body } } }'
  if gh api graphql -f query="$query" -F owner="${GH_REPO%%/*}" -F repo="${GH_REPO#*/}" -F number="${discussion##*/}" \
       --jq '.data.repository.discussion' > "$work/discussion.json" 2>/dev/null && [ -s "$work/discussion.json" ]; then
    python3 -c 'import json, sys; print(json.load(open(sys.argv[1]))["body"], end="")' "$work/discussion.json" > "$work/discussion.md"
    if [ "$(cat "$work/discussion.md")" = "$(cat "$work/new.md")" ]; then
      echo "ℹ️ **Release page** — its discussion already has this page" >> "$summary_out"
    elif GH_TOKEN="${DISCUSSION_TOKEN:-$GH_TOKEN}" gh api graphql -f query='mutation($id: ID!, $body: String!) {
             updateDiscussion(input: {discussionId: $id, body: $body}) { discussion { url } } }' \
           -F id="$(python3 -c 'import json, sys; print(json.load(open(sys.argv[1]))["id"])' "$work/discussion.json")" \
           -F body=@"$work/new.md" > /dev/null; then
      echo "✅ **Release page** — its [discussion]($discussion) updated" >> "$summary_out"
    else
      echo "::warning title=Release page::the discussion ($discussion) could not be updated: its author, the release's (the release app), can edit it; give the app the Discussions (read and write) permission"
    fi
  else
    echo "::warning title=Release page::the discussion ($discussion) could not be read"
  fi
fi
