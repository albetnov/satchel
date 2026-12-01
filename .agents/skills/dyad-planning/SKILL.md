---
name: dyad-planning
description: Plan and track Dyad work. Use when creating or reorganizing tasks, deciding whether work needs a separate task, or defining acceptance criteria.
---

# Dyad planning

Record meaningful work as a task with a clear title, relevant path scopes, and
acceptance criteria that describe the outcomes to verify. Dyad supplies task IDs;
title numbering is optional. Use parent relationships when they clarify how
work relates, without requiring a particular depth or hierarchy.

Create additional tasks only when work needs independent ownership, persistent visibility, or a separate completion contract. Keep implementation steps in your own plan when they do not need a separate ledger record. Existing numbered tasks remain valid.

## Use the ledger

For MCP v2 `start_task`, `record_decision`, and `complete_task`, supply a
unique request_id for each logical operation and reuse it when retrying.

1. `search` for prior decisions and open questions before planning.
2. Under MCP v2, `start_task` to claim the task and use its returned execution
   context; under v1, call `claim_task` then `get_task_execution_bundle`.
3. Turn an ambiguity into `raise_open_question`; move the task to `blocked`
   until it is answered.
4. Record consequential architectural decisions with `record_decision` under
   MCP v2 (`raise_decision_request` under v1). Routine implementation choices
   and deferrals need no ADR; summarize remaining work on the task.
5. Report progress with `update_task_status`. Once every acceptance criterion
   is satisfied, use `complete_task` under v2 or `update_task_status` under v1,
   with a summary of decisions, verification, and any deferred scope.
