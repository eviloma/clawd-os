// Permission requests (D-45, spikes/permission-race): what the device sees and what the hook prints.
import { clip, projectOf, toolSummary } from './tracker.js';

export type Answer = 'allow' | 'deny' | 'always';

/**
 * The rule "Always" adds to .claude/settings.local.json. The spike showed that
 * permission_suggestions[0] can be session-only, so the bridge writes its own rule.
 * Only for tools where a narrow rule makes sense.
 */
export function alwaysRule(tool: string, input: any): { toolName: string; ruleContent?: string } | null {
  if (tool === 'Bash' && typeof input?.command === 'string' && input.command.trim()) {
    return { toolName: 'Bash', ruleContent: input.command.trim() };
  }
  if (tool === 'WebFetch' && typeof input?.url === 'string') {
    try {
      return { toolName: 'WebFetch', ruleContent: `domain:${new URL(input.url).hostname}` };
    } catch {
      return null;
    }
  }
  if (tool.startsWith('mcp__')) return { toolName: tool };
  return null;
}

/**
 * Tools whose "permission" is really a question for the user (the answer is
 * the content, not yes/no): the device can't answer them, so they are shown
 * as an "asks" notification and the terminal keeps the dialog.
 */
export const QUESTION_TOOLS = new Set(['AskUserQuestion']);

/** Text of the first question of an AskUserQuestion call. */
export function questionText(input: any): string {
  const q = input?.tool_input?.questions?.[0]?.question;
  return clip(typeof q === 'string' && q.trim() ? q : 'Claude має питання');
}

export function permRequest(id: string, input: any) {
  const tool = String(input?.tool_name ?? '');
  return {
    t: 'perm_request',
    id,
    sid: String(input?.session_id ?? ''),
    project: projectOf(input?.cwd),
    tool,
    summary: toolSummary(tool, input?.tool_input) || clip(JSON.stringify(input?.tool_input ?? {})),
    can_always: alwaysRule(tool, input?.tool_input) !== null,
  };
}

/** JSON the PermissionRequest hook prints for Claude Code. */
export function hookOutput(answer: Answer, input: any) {
  const decision: any = { behavior: answer === 'deny' ? 'deny' : 'allow' };
  if (answer === 'deny') decision.message = 'Відхилено на пристрої Clawd';
  if (answer === 'always') {
    const rule = alwaysRule(String(input?.tool_name ?? ''), input?.tool_input);
    if (rule) {
      decision.updatedPermissions = [
        { type: 'addRules', rules: [rule], behavior: 'allow', destination: 'localSettings' },
      ];
    }
  }
  return { hookSpecificOutput: { hookEventName: 'PermissionRequest', decision } };
}

/** Key that matches a PermissionRequest with the PostToolUse of the same call. */
export const callKey = (input: any) =>
  `${input?.session_id ?? ''}|${input?.tool_name ?? ''}|${JSON.stringify(input?.tool_input ?? null)}`;
