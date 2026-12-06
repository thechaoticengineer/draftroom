# Draftroom

![Draftroom reviewing a selected sentence](docs/draftroom.png)

Draftroom is a prototype desktop editor that wraps the Codex CLI to help you improve your written English while drafting Substack posts. You write the draft and make each revision. Codex points to specific passages, explains its feedback, and gives you a hint before you try a change.

## Run on Omarchy

```sh
./bin/build
./build/draftroom
```

Build with Qt 6, `qmake6`, `make`, and a C++17 compiler. Recording import and export use the desktop file chooser. Reviews require the Codex CLI, a signed-in session (`codex login`), and access to GPT-6.2 Sol.

Install or update a published version by downloading its `.pkg.tar.zst` from [GitHub Releases](https://github.com/thechaoticengineer/draftroom/releases) and running `sudo pacman -U` with the downloaded file. The package adds Draftroom to the Omarchy launcher.

To install from a checkout, run `./bin/install`. To build the local package alone, run `makepkg -f` from `pkgbuild/`.

## Write and revise

1. Pick a draft or choose **New draft**. Draftroom saves your title and text as you work and reopens the most recent draft.
2. Select a passage or leave the cursor in the body and choose **Review with Codex**. The panel scores the reviewed text out of 100 based on clarity, grammar, and phrasing. Hover over an underlined passage to see the issue and a hint. Click the passage to find its note in the panel, or click the quotation in a note to jump back to it.
3. Try a change in the editor. After you edit the marked passage, **Show example** reveals a local suggestion when one is available. Review again to get feedback on the latest version and what improved since the previous comparable review.
4. Choose **Attach audio** to add your recording to the draft. **Play** opens it in your audio player. When ready, copy your title into a new Substack article, use **Copy body** to transfer your text, and upload the file exported by **Save audio**. [Substack voiceover instructions](https://support.substack.com/hc/en-us/articles/7265784112916-How-do-I-add-a-voiceover-to-my-Substack-post)

The draft library and copies of recordings live under `${XDG_DATA_HOME:-$HOME/.local/share}/draftroom`. Starting a review sends the title, selected text or draft body, and the previous reviewed text and assessment to Codex for comparison.

The counter below the editor updates as you type. It counts words and characters in the draft body, including spaces and line breaks in the character count. **Activity** shows totals across all drafts, writing streaks, and a calendar of the last 12 months. A day is marked when a body change saves locally. Drafts written before tracking began contribute to the totals, and the calendar starts collecting days with the next saved edit.

| Shortcut | Action |
| --- | --- |
| Ctrl+N | New draft |
| Ctrl+S | Save now |
| Ctrl+F | Find in the current draft body |
| Ctrl+H | Find and replace in the current draft body |
| Enter / Shift+Enter | Next or previous match in the find bar |
| Enter | Replace the active match from the replacement field |
| Esc | Close the find bar and return to the editor |
| Ctrl+Enter | Review the selection or draft |
| Ctrl+Z | Undo a text edit or a batch replacement |
| Ctrl+Shift+Z | Redo a text edit |
| Ctrl+Q | Close Draftroom |

## Verify

```sh
./bin/test
DRAFTROOM_LIVE_CODEX=1 ./bin/test liveCodexReviewAndRevision
```

The first command tests autosave, draft persistence, review annotations, and recording attachment and export. The second sends two versions of a fictional draft to the signed-in Codex CLI.

## Release a version

GitHub Actions runs the Qt tests and builds an Arch x86-64 package on pushes and pull requests targeting `main`. Local builds use the version in `VERSION` for both the application and the Arch package.

To release, push a tag in the form `vMAJOR.MINOR.PATCH`, such as `v0.1.2`. The workflow uses the tag's version for both the application and the Arch package, then publishes the package to GitHub Releases after the tests and build pass.
