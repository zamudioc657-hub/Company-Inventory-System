// How a notification looks: an icon, a short headline, one plain sentence and "5 min ago".
// The server stores one line of text; it is turned into headline and sentence here, so older ones look the same.
import { html, raw, dateTime } from './util.js';
import { icon } from './icons.js';

const LOOK = { stock: ['box', 'warn'], report: ['receipt', 'info'], review: ['check', 'ok'], void: ['alert', 'bad'], overdue: ['history', 'warn'], security: ['key', 'warn'] };

export function friendly(n) {
  const t = n.title;
  let m;
  if ((m = /^Out of stock: (.+)$/.exec(t))) return { head: 'Out of stock', text: `${m[1]} has run out. Time to restock.` };
  if ((m = /^Low stock: (.+) \((\d+) left\)$/.exec(t))) return { head: 'Running low', text: `Only ${m[2]} left of ${m[1]}.` };
  if ((m = /^Overdue rental: (.+?) - (.+)$/.exec(t))) return { head: 'Rental not returned', text: `${m[2]} still has ${m[1]}.` };
  if ((m = /^Transaction (\S+) was voided by (.+)$/.exec(t))) return { head: 'Sale voided', text: `${m[2]} voided ${m[1]}.` };
  if ((m = /^(.+) submitted a sales report for (\S+?)( \(late\))?$/.exec(t))) return { head: 'Report to review', text: `${m[1]} sent the report for ${m[2]}${m[3] ? ', turned in late' : ''}.` };
  if ((m = /^Your report for (\S+) was (\w+)(?:: (.*))?$/.exec(t))) return { head: `Report ${m[2]}`, text: `Your report for ${m[1]} was ${m[2]}.${m[3] ? ` Reason: ${m[3]}` : ''}` };
  if (n.kind === 'security') return {
    head: 'Set your PIN',
    text: /see your password/i.test(t) ? 'Set a 4-digit PIN to confirm sensitive actions.' : t,
  };
  return { head: 'Update', text: t };
}

export function ago(stamp) {
  const seconds = Math.max(0, (Date.now() - new Date(stamp.replace(' ', 'T')).getTime()) / 1000);
  if (seconds < 60) return 'Just now';
  if (seconds < 3600) return `${Math.floor(seconds / 60)} min ago`;
  if (seconds < 86400) return `${Math.floor(seconds / 3600)} hr ago`;
  if (seconds < 172800) return 'Yesterday';
  return dateTime(stamp);
}

// the inside of one notification button
export function noteBody(n) {
  const f = friendly(n);
  const [name, tone] = LOOK[n.kind] || ['bell', 'info'];
  return html`<span class="note-ico ${tone}">${raw(icon(name, 18))}</span>
    <span class="note-text"><strong>${f.head}</strong><span>${f.text}</span><small>${ago(n.created_at)}</small></span>
    ${n.read ? '' : html`<i class="note-dot" title="Not read yet"></i>`}`;
}
