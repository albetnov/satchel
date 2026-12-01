---
name: dyad-migration
description: Port existing Markdown specs, task lists, flow docs, and decision logs into the Dyad ledger. Use when a repository has TASKS.md, FLOW.md, a product spec, or docs/ that should become Dyad tasks, ADRs, questions, project attachments, or releases.
---

# Dyad migration

Move a project's written plan into the ledger. Source files are evidence; the ledger becomes the place work is read and changed.

For MCP v2 `record_decision`, `start_task`, and `complete_task`, supply a unique
request_id for each logical operation and reuse it when retrying.

## 1. Inventory the sources

Start with the files the user named. Otherwise scan the repository root for TASKS.md, FLOW.md, README.md, PRODUCT.md, DESIGN.md, ROADMAP.md, DECISIONS.md, and every Markdown file under docs/. Skip generated files, vendored code, and agent-instruction files such as AGENTS.md and CLAUDE.md.

Classify each file:

| Role | Signals | Ledger shape |
| --- | --- | --- |
| spec | requirements, architecture, screens, flows | project attachment; tasks only for explicit work |
| tasks | phases, checkboxes, legacy IDs, Done when | tasks and releases |
| decisions | settled decisions, decision log, ADRs | ADRs |
| questions | open decisions, TBD, decision needed | open questions |
| reference | schemas, API, runbooks | project attachment |
| mixed | several of the above | split by section |

For each file, read the opening and every heading, then record its role, status legend, units, and references. Present the inventory and the intended ledger shape. Proceed when the set is the files the user named; ask once when the scan found extra candidates.

Completion: every candidate has a role and every unit that will become a task, decision, or question is counted.

## 2. Preserve provenance

Attach every source file to the project with attach_file and no task_id. Caption it Source: plus the repo-relative path, or the absolute path when the file sits outside the repository, and keep the original filename. On a rerun, reuse the current project attachment with the same caption; when the source changed, call update_attachment with the source path and keep one current revision.

Read large files back with get_attachment and read_in_ranges. Markdown sections resolve by heading title, so a citation survives line shifts.

Call get_project. When its description is empty, set a short cover with update_project: one sentence of purpose, then a Sources list naming each attachment and filename. Leave a non-empty cover untouched.

Completion: each source file has one current ATT-n and the cover points at it when the cover was empty.

## 3. Port decisions

Port consequential architectural decisions and standing architectural constraints from settled decisions or decision logs. Preserve ordinary deferrals and remaining work in the relevant task or source attachment; raise an open question for an unresolved product requirement. A dropped task row becomes a cancelled task in step 5.

Under MCP v2, call record_decision with status proposed or accepted. Under v1,
call raise_decision_request and accept settled decisions with update_decision_status.
Supply:

- title: the choice in one sentence. Use the bold lead when the source has one, Defer: plus the item for a deferral, otherwise the full decision cell.
- context: Source ATT-n, the section heading, and the stated reason.
- decision: the chosen behavior.
- options_considered: only alternatives the source states.
- consequences: only consequences the source states.
- path_scopes: only concrete repo paths or globs the source names.

Accept it with update_decision_status when the source calls it settled, confirmed, decided, or dropped. A decision-log row is settled. Leave it proposed when the source records a proposal.

Search the exact title and one distinctive phrase before creating. Reuse an existing record. When an existing accepted ADR disagrees with the source, raise a high-priority open question that names both records; the accepted decision keeps its force.

Completion: every consequential architectural decision has a DEC-n or an existing matching record, and no option or consequence was invented.

## 4. Port releases

Declare a release only for an explicit version milestone with a tag, such as v1.0.0 or v1.0.0-beta. Call declare_release with the name and version_tag; copy git_commit, git_tag, and git_remote_url only when the source records them. Assign imported tasks with release_id on create. Phases and epics are tasks, not releases.

Completion: every source version milestone has a REL-n, and no phase was turned into a release.

## 5. Port tasks

Build the tree from the task document's own structure:

- a phase or epic heading becomes a root task;
- a version milestone heading is a release declared in step 4; its child rows become tasks under the nearest phase task or as roots;
- a checkbox row or task-entry heading becomes a task under the enclosing heading;
- nested bullets become tasks to the third level; deeper detail stays in the third-level task's description;
- shipped lists, backlog lists, and later lists contain task rows too.

Only checkbox rows, task-entry headings, and list rows under a phase, priority, shipped, backlog, later, or version heading become tasks; prose notes stay in the source attachment.

For each row:

| Field | Value |
| --- | --- |
| title | the source ID and title, such as P1-01 — Configurable Home canvas; a phase heading drops a trailing status phrase introduced by an em dash or hyphen, so Phase 1 — complete becomes Phase 1 |
| description | Legacy ID: the source ID when present; Source: ATT-n and the section heading; then the source body verbatim, including Shipped, Depends on, and any open-decision prose already ported as a question |
| path_scopes | concrete repo paths or globs the source names; empty when it names none |
| acceptance_criteria | one {text, satisfied} entry per Done when bullet; one prose paragraph is one criterion; satisfied is true only when the source task is done; empty when the source has no Done when |
| parent_id | the imported enclosing task |
| release_id | the milestone imported in step 4; otherwise empty |

Create parents before children. Create sibling tasks one at a time with `create_task`, then feed their returned IDs into the next level. Read records with named get tools and make metadata or deletion changes one record at a time; v2 has no batch task tools. V1 keeps its existing batch tools and semantics. A summary row and a detailed entry that share a legacy ID are one task: create the detailed entry and fold the summary line into its description. A summary row whose title matches a detailed entry after removing the legacy ID and status words is also the same task; fold it into the detailed entry. A row with no ID is its own task and uses its title alone.

Map the source mark:

| Source | Dyad | Apply |
| --- | --- | --- |
| [ ], no mark | unassigned | leave it |
| [~], active | in_progress | start_task (v2) or claim_task (v1); the claim sets the status |
| [x], done, shipped | done | complete_task (v2) or claim_task then update_task_status (v1); every criterion satisfied |
| [!], blocked | blocked | start_task (v2) or claim_task (v1), then update_task_status |
| [-], dropped | cancelled | update_task_status |
| [>], moved | follows the destination | when the destination names a legacy ID in the source, fold the row into that task's description; otherwise create it under the destination heading when that heading exists in the same source; otherwise cancelled with the destination in the summary |
| unknown mark | unassigned | report it |

Set a root phase's status from its heading: complete, done, or shipped is done (claim, then done); confirmed, active, or in progress is in_progress (claim only); backlog, later, or planned is unassigned; no qualifier is unassigned.

Claim with agent_id dyad-migration; the claim is audit metadata and stays on the imported task. Put the source section in every status update; an in-progress claim has no summary field, so the description carries the source. Mark a task done only when the source marks it done. When a parent is marked complete but a child remains open, set the parent in_progress and raise a high-priority open question naming the gap.

Completion: every source task unit is represented by a TSK-n (a folded row shares the detailed entry), its parent chain matches the source, and its status matches the legend.

## 6. Port open questions

Raise a question for every unresolved ask: an Open decision field, TBD, decision needed, unclear, a question mark, or a backlog row without a Goal, Scope, or Done when field. Use raise_open_question with:

- question: the source sentence, unchanged.
- context: Source ATT-n, the section heading, and the choice it gates.
- priority: the source label, otherwise medium.
- task_id: the imported task when the ask sits inside one.
- release_id: the imported milestone when the source names one.
- path_scopes: only concrete repo paths or globs.

Keep migrated questions open. Record an answered question as an ADR only when it establishes a consequential architectural decision. Search the exact question text before creating and reuse an existing open question.

Completion: every unresolved ask has a Q-n, and no resolved ask was left open.

## 7. Apply, verify, report

Apply statuses after the tree exists, parents last. Then verify against the inventory:

- every source file has one current ATT-n;
- every consequential architectural decision, question, and task unit has its DEC-n, Q-n, or TSK-n, or a reused existing record;
- every source legacy ID names exactly one imported task; a cross-reference in another description does not create a second task;
- every imported done task is done with all criteria satisfied, every blocked task is blocked, and every cancelled task is cancelled;
- search returns a sample of imported titles, decisions, and attachment content;
- list_attachments shows every source file at its ATT-n.

Report one mapping table: source file to ATT-n, decisions to DEC-n, questions to Q-n, tasks to TSK-n, releases to REL-n. Name every unit left unported and why.

Leave the source files in place and name them in the report. Delete a source only when the user explicitly asked for removal, and only after this verification. On a rerun, create only missing units; update the attachment revision when the source changed; leave existing tasks, decisions, and questions untouched and report the drift.

Completion: the mapping table accounts for every unit counted in step 1.
