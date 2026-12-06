---
name: markdown-submission-history
description: Prepare and submit Markdown coursework while preserving a concise, repository-visible record of each new .md submission. Use when adding or revising Markdown assignment files in this project.
metadata:
  version: "22.0"
---

# Markdown Submission History

Use this skill for Markdown coursework submitted to this repository.

## Submission workflow

1. Keep the assignment's original filename and save it as a UTF-8 `.md` file at the repository root unless the task specifies another location.
2. Before committing a new Markdown file, update `选做/markdown-submission-history/CHANGELOG.md` with one new entry. Record the date, filename, a short topic summary, and the main learning or writing elements added.
3. Check that the document has one meaningful top-level title, a readable heading hierarchy, fenced code blocks with language labels where applicable, and source links for externally referenced material. Embed experiment screenshots with repository-relative paths and captions stating what each image shows.
4. Commit the Markdown file and its changelog update together. Use a short message that identifies the submission, such as `Add Linux command practice`.

For submission of existing user-supplied reports, preserve the finished Markdown and PDF contents. Check the PDF pairings and repository-relative image references, and upload the requested reports plus their referenced images while retaining relative subdirectories. Map a duplicated local wrapper folder to the single repository folder named by the user. Include separate source files or build artifacts only when requested or linked as required attachments.

## Practice-report additions

For command-practice reports, give each command or task its own third-level heading. State the command, its purpose, the observed result, and any environmental limitation or correction. Preserve useful caveats such as shell built-ins not being located by `which`, prerequisite files for examples, permission boundaries, and differences between WSL and a full Linux system.

For assembly experiments, connect each relevant source statement to the generated instructions. Trace parameters, return addresses, saved frame pointers, stack space, and return values through calls and returns. Distinguish what screenshots show from what follows from the calling convention.

When the assignment requires both Markdown and PDF, generate the PDF from the completed Markdown and inspect its pages before committing. Keep the two versions in sync and record the new Markdown submission in the changelog.

## Record boundaries

The changelog is an index of Markdown submissions, not a copy of the coursework. Do not alter older entries when adding a later submission unless correcting a factual mistake.

## Integrated coursework and exemplar improvements

For an assignment that combines an experiment with textbook or video learning, keep a standalone experiment report when requested, and include its full analytical content at the beginning of the main assignment. Keep one signature, originality statement, and course attribution for the whole assignment; remove only duplicate introductions from its embedded experiment. Retain one top-level title per document. Verify the textbook's actual chapter title, section headings, page range, and software version before outlining the learning report.

When a later week reuses an earlier experiment, follow the explicitly requested experiment number rather than inferring a replacement from the week or textbook chapter. Preserve its full analytical body and screenshots, while rebuilding the integrated title and chapter-specific references. Keep textbook demonstration values and proposed validation methods distinct from the student's operational records; organize AI-assisted learning around questions and checked answers rather than invented dialogue or new execution logs.

When a provided exemplar improves the report, adopt its useful structure without copying its authorship, screenshots, or personal experience. For kernel experiment reports, open with the actual short setup/run command block, then briefly explain relevant directories and file roles. Introduce early results with a short mechanism analysis; explain each operation and result before its screenshot, followed by a factual caption. Place extended source analysis later instead of collecting consecutive images without explanations. Apply the same structure to standalone and embedded experiment reports. For the mykernel report, “实验源码” refers to the supplied setup/run shell commands, not full C files; do not carry its exact commands or file names into different experiments. Pin source versions, preserve attribution, and identify learning edits.

For kernel boot tracing, distinguish the reset stop, generic initialization, task creation, exec preparation, and actual user-mode execution. Explain bzImage versus vmlinux and the QEMU pause/debug options. Separate PID 0's idle path from PID 1's kernel_init/exec path; task creation is not an ordinary direct function call. Use only identifiable stack frames and corroborate incomplete backtraces with source. Keep observed course-tree line numbers separate from upstream version references.

For system-call learning, separate library APIs, architecture ABIs, entry/exit code, and service handlers. Verify registers, call numbers, and hardware-versus-software context saving for each architecture; distinguish privilege transitions from task switches. When the user excludes video work, omit the video section rather than adding assumed viewing records.

Analyze both first execution and resuming a suspended task. For time-slice examples, cover a forward transition such as 0 to 1 and a wraparound transition such as 3 to 0; connect register changes, saved stack contents, continuation labels, and log ordering. Distinguish an interrupt requesting scheduling from the point where switching actually occurs. Explain architecture and compiler assumptions rather than presenting a teaching example as production kernel code.

Center the learning report on concrete questions, causes, solutions, and supporting evidence. Cover the assigned textbook and video topics separately. Use operational records for observed results and clearly labelled execution diagrams or theoretical output for source-derived behavior; do not invent execution logs, troubleshooting history, or video timestamps.

On each new coursework submission, review the current skill against the task and any supplied exemplar, add only improvements supported by that use, and record the submission plus skill changes in the existing changelog. Preserve previous entries.

When the user requests a batch with one final skill update, finish and check all reports first, then make one shared skill revision and one changelog entry listing the batch. For a summary report, link to the actual submitted reports and provide a short reading introduction for each; do not substitute local source-material paths or invent earlier experiment titles.

When supplied notes and screenshots disagree, verify numeric results against the original images and the matching source version. Distinguish executable architecture from syscall ABI, service-handler breakpoints from hardware entry, and task-construction fields from final process identity. Explain fork, exec, privilege transitions, and task switches separately; yield does not guarantee alternation. State the exact instruction boundary required for stack-pointer comparisons. Preserve original test attachments and identify corrections to comments or proposed improvements in the analysis rather than presenting them as executed results.

When separate experiment and assignment PDFs are requested, export each from its corresponding final Markdown. Check Chinese fonts, code wrapping, tables, screenshots, page breaks, and source links. Validate repository-relative assets and internal links before submitting all requested outputs, assets, skill changes, and the new changelog entry together. Exclude textbook PDFs and temporary conversion files.

## Task-requirement audit

Before drafting or revising reports, map every task-page requirement to a specific report section. Check publication requirements separately from technical analysis: explicitly name the actual author as “真实姓名”, include “原创作品转载请注明出处”, and provide the named MOOC course with its exact clickable URL when required. A course link in references alone does not replace the originality statement. Verify both standalone reports and integrated assignments, including their exported PDFs; retain already-compliant documents without unnecessary rewriting. Submit to course platforms only when separately authorized.

Check task-specific conclusions and diagrams as well as headings: generalize system-call handling to ordinary interrupts when required; explain first execution and saved kernel/user stack layouts for fork and exec; relate scheduling to Linux's general execution process. For a final learning summary, index every actual experiment by number, add a useful introduction and current assignment links, and cover both gains and regrets. Preserve original observations and assets; label source-derived diagrams as mechanism illustrations. After a batch audit, make one shared skill revision and one changelog entry, with a concise requirement-to-report checklist when useful.

## Build-based experiments

For reports that walk through an IDE build (static library, DLL, linker settings), present each configuration step as a table of 设置位置 / 设置项 / 值 / 作用 instead of prose, and quote the produced artifact sizes so that an import library can be told apart from a static library. Keep link-time needs (the import `.lib` on the linker line) separate from run-time needs (the `.dll` beside the `.exe`), and name the error each omission produces. When the task requires a conditional breakpoint, show both the settings window and the stopped frame, and cite a loaded-module window as evidence that the code under the breakpoint really lives in the library.

Number figures strictly in order of appearance and keep the figure-list table consistent with the captions; a run result placed before the debugging section must not keep a later number. If the task explicitly demands full-screen captures, keep them uncropped at page width and restate the decisive lines (build summary, program output) as text blocks in the body rather than cropping the images.

## Multi-week batches

For a request covering several consecutive weeks, confirm the week-to-chapter-to-experiment mapping from the course teaching plan before drafting; do not infer it from a simple N-1 rule, because the experiment number, textbook chapter, and video topic can advance at different rates. Build each week as one integrated document: the full experiment body first, then chapter-specific learning questions, then the named video topic. Keep one signature, originality statement, and course attribution per document; put the course URL in visible text as well as in the link target so that it survives PDF export and plain-text checks.

For the final summary in such a batch, index the weekly submissions actually uploaded, not only the standalone experiment reports, and give each entry a one-line reading note. Verify every relative link from the summary's own directory, including links into earlier weeks and the standalone report folders.

When wide screen-capture composites make terminal text unreadable at page width, crop the weekly copy to the evidence area and retain the uncropped originals in the standalone experiment report; record the presentation change in the changelog. Group each image with its caption in one unbreakable block, keep the caption on the same page as the image, and check the exported pages for orphaned captions and mostly blank pages.

## Screenshot provenance for system-call labs

When the assignment demands genuine run screenshots, never render terminal text into an image from a captured log: the figure must come from a terminal emulator that actually displayed the session. Capture real keystroke-driven sessions in a real `xterm`: on a hidden virtual display (`Xvfb`, grabbed with `import -window`) so nothing appears on the user's desktop, or on WSLg's `:0` when the user asks for the window to pop up on their own screen. Under WSLg add `-xrm "XTerm*allowSendEvents: true"` and send keys to the window rather than to the focus (`xdotool type --window "$WID"`, because no window manager grants input focus), and take the window id from `xwininfo -root -tree` since `xdotool search` finds nothing under Weston. Drive the session as the ordinary user, keep the shell prompt identical to the user's own, and crop only the empty area below the last line. Where the environment cannot supply the data a command needs, state the substitution in its own subsection and label any seeded fixtures as test data — for example WSL has no `utmp`, so `who` prints nothing until records are written; explain that `login` and `sshd` perform that step on a real system instead of implying a live login on the test box. Pair every claimed format match with a byte-level check such as `diff` between the system tool and the reimplementation, and quote the decisive output in the body.

## Independent reports and WSL driver labs

When one week contains several independent assignments, give each its own Markdown and PDF pair and keep its linked attachments in that report's directory. Follow the user's assignment boundaries even when one report contains several examples. For textbook notes, record the edition, chapter and printed page range. Identify the PDF page range as well when a scan uses different numbering. Describe electronic note images as electronic, with the Cornell cue, notes and summary areas visible.

For an external module in WSL2, record the complete `uname -r` value, including any local suffix. If the default build directory is absent, use an available matching kernel build tree and explain how the match was checked. When module versioning is enabled, check that the tree provides the relevant `Module.symvers`. Tie each claim to actual build output, registration, user-space I/O or cleanup. Record the dynamically assigned device number from the run and describe material differences between the textbook implementation and the code compiled for that kernel.

When full-screen captures and a student identifier are required, show the identifier in the real terminal before running the commands. On Xvfb, let the terminal fill the display, capture the root window and verify that each original PNG matches the framebuffer dimensions. Keep the complete frame when embedding the image. Quote decisive lines in the report so the evidence is readable at print size. For a memory-backed character device, use an actual read-back comparison and record the observed byte count and cleanup checks.

## Cross-platform shell and batch reports

When one task must be solved on both Linux and Windows, lead with both finished sources if the user asks for the code first, then explain the platform constraint that shaped them. The shared design point is that each script has to keep two read positions moving at once: name the mechanism the platform actually offers — awk opens an independent stream per file with `getline < file`, while `cmd` has only one implicit stream through `for /f`, so the second file must be attached to a numbered handle and advanced with `set /p <&N`. State the consequence as part of the design, not as an afterthought: whichever file ends first, the other one's remaining lines are appended, and the sample output's tail shows which file was shorter.

Test every case the task lists (normal, very large, one file empty, both empty) with its own real screenshot, and cross-validate the two independent implementations with `diff --strip-trailing-cr` instead of judging by eye. Quote line counts and `time` output; when `real` is far above `user + sys`, attribute it to file-system latency (in WSL, `/mnt/c` is a 9p mount) rather than to the algorithm, and re-run on the native file system before quoting a ratio. When comparing alternatives, give measured pairs on the same data — a per-line `goto` loop took 122.59 s against 11.73 s for `for /f` on 100k x 2 — and name the defect that disqualifies a shorter one-liner, such as `paste -d'\n'` emitting trailing empty lines when the two files differ in length.

## Windows batch specifics

`set /p` ends a line at CR, so a LF-only file is swallowed whole into one variable: require CRLF input, or say plainly which copy is under test. `cmd` parses a `.bat` in the OEM code page, so UTF-8 Chinese `rem` comments desynchronise the byte stream and the tail of a comment is executed as a command — keep batch comments ASCII and explain the cause when a reader would otherwise expect Chinese. A `goto` out of a `for /f` body discards the remaining iterations, so the loop must not break early when the second file runs out. Record the approach's boundary conditions as scope rather than as defects: `for /f` skips blank and `;`-prefixed lines, `if defined` cannot separate an empty line from EOF, and delayed expansion eats `!`. When no Windows console can be captured in the automation environment, run the `.bat` through `cmd.exe` inside the captured terminal session and say so in the caption instead of implying a native console grab.

## Chapter-only weeks and report reorganization

When a week has no experiment or video, state that explicitly in the header and build the report from the textbook chapter alone; do not invent a lab section or viewing record. When previously submitted standalone reports are reorganized into weekly folders, use `git mv` to keep history, preserve each report's internal relative assets, update every cross-report index and audit link, and remove the obsolete aggregator README. For a long index table that would otherwise split after only a few rows, place an invisible `<!-- pagebreak -->` marker before its section and convert it to a forced page break in the PDF export; keep small tables unbreakable and allow only long tables to split with a repeated header.

## Buffer-overflow and memory-safety labs

For a stack-overflow (or similar memory-corruption) assignment, lead with the operational sequence — setup, compile flags, debugger-derived addresses, payload layout, run result — and keep a separate section for problems, each written as 现象 / 原因 / 处理 / 验证. Put the frame layout in a table (buffer start, saved frame pointer, return slot, offset relative to the buffer) and state that the buffer's stack footprint differs from its declared size when alignment applies, so the return slot offset must be measured rather than inferred from the declaration.

Never present a debugger address as the run-time address: gdb adds its own environment, so the real stack can sit kilobytes away. Record how the run-time address was actually obtained (address scan over a range, oversized NOP sled, or an address printed by the program), and keep the scanned value visibly separate from the gdb value in prose and in tables.

For privilege escalation, treat the setuid bit and the file owner as two separate conditions: `chmod u+s` leaves euid equal to ruid when the owner is the invoking user, and `chown` clears the setuid bit, so the order is chown first, then chmod. Explain the shell's privilege drop (`/bin/sh` pointing at bash) as a defense distinct from ASLR, and give each its own contrast experiment with the observed return code or uid output.

When the environment's default shell is not bash (for example `/bin/sh` already linked to zsh), bracketed paste can collapse a multi-line paste into one command; record the remedy that actually worked for that shell instead of the bash-only `bind` command. A shell spawned by shellcode inherits only the target process's environment, so missing `PATH` or `TERM` must be repaired before further commands run, and the report should not read those failures as attack failures.
