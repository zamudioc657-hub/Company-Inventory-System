// Hand-drawn SVG / CSS charts. No external libraries, so the app works offline.
import { html, raw, esc, money, num } from './util.js';

// slices drawn in the darker colours get white labels
const DARK_SLICES = new Set([0, 1, 4, 6, 7]);
export const PALETTE = ['#94763a', '#1c1b19', '#a39e92', '#c9b27a', '#4a4741', '#d6d1c4', '#755c2b', '#6b675e', '#e4d8b8'];

function niceMax(v) {
  if (v <= 0) return 10;
  const exp = Math.pow(10, Math.floor(Math.log10(v)));
  for (const m of [1, 2, 2.5, 5, 10]) if (m * exp >= v) return m * exp;
  return 10 * exp;
}

const short = (v) => {
  if (v >= 1e6) return `${+(v / 1e6).toFixed(1)}M`;
  if (v >= 1e3) return `${+(v / 1e3).toFixed(1)}k`;
  return String(+v.toFixed(2));
};

/**
 * Column chart. data: [{ label, value, tip }]
 * opts: { fmtAxis, fmtTip, labelFmt }
 */
export function barChart(data, opts = {}) {
  const W = 620, H = 230, L = 48, R = 8, T = 10, B = 28;
  const fmtAxis = opts.fmtAxis || short;
  const fmtTip = opts.fmtTip || ((v) => num(v));
  const labelFmt = opts.labelFmt || ((l) => l);

  if (!data.length) return html`<div class="empty">No data for this period.</div>`;
  const max = niceMax(Math.max(...data.map((d) => d.value), 0));
  const pw = W - L - R, ph = H - T - B;
  const slot = pw / data.length;
  const bw = Math.max(2, Math.min(34, slot * 0.7));

  let svg = `<svg class="chart-svg" viewBox="0 0 ${W} ${H}" role="img">`;
  for (let i = 0; i <= 4; i++) {
    const y = T + ph - (ph * i) / 4;
    svg += `<line class="grid" x1="${L}" x2="${W - R}" y1="${y}" y2="${y}"/>`;
    svg += `<text x="${L - 6}" y="${y + 3}" text-anchor="end">${esc(fmtAxis((max * i) / 4))}</text>`;
  }
  const every = Math.ceil(data.length / 12);
  data.forEach((d, i) => {
    const h = max ? (d.value / max) * ph : 0;
    const x = L + slot * i + (slot - bw) / 2;
    const y = T + ph - h;
    svg += `<rect class="bar" x="${x.toFixed(1)}" y="${y.toFixed(1)}" width="${bw.toFixed(1)}" height="${Math.max(h, d.value > 0 ? 1 : 0).toFixed(1)}" rx="1.5"><title>${esc(labelFmt(d.label))}: ${esc(d.tip || fmtTip(d.value))}</title></rect>`;
    if (i % every === 0) svg += `<text x="${(x + bw / 2).toFixed(1)}" y="${H - 9}" text-anchor="middle">${esc(labelFmt(d.label))}</text>`;
  });
  svg += '</svg>';
  return raw(svg);
}

export const moneyBars = (data, labelFmt) => barChart(data, {
  fmtAxis: (v) => '$' + short(v),
  fmtTip: (v) => money(v),
  labelFmt,
});

/** Horizontal bars as plain HTML. rows: [{ name, value, text, tone, mark }] */
export function hbars(rows, max) {
  if (!rows.length) return html`<div class="empty">Nothing to show.</div>`;
  const top = max || Math.max(...rows.map((r) => Math.max(r.value, r.mark || 0)), 1);
  return html`${rows.map((r) => html`
    <div class="hbar" data-open="${r.open || ''}">
      <div class="name" title="${r.name}">${r.name}</div>
      <div class="track"><div class="fill ${r.tone || ''}" style="width:${Math.max((r.value / top) * 100, r.value > 0 ? 1.5 : 0).toFixed(1)}%"></div>${r.mark ? html`<div class="mark" style="left:${((r.mark / top) * 100).toFixed(1)}%" title="Minimum level"></div>` : ''}</div>
      <div class="nowrap">${r.text}</div>
    </div>`)}`;
}

/** Donut with a legend. data: [{ label, value }] */
export function donut(data, centerLabel = '') {
  const items = data.filter((d) => d.value > 0);
  const total = items.reduce((a, d) => a + d.value, 0);
  if (!total) return html`<div class="empty">No stock to show.</div>`;

  const cx = 95, cy = 95, r = 78, inner = 48;
  let angle = -Math.PI / 2;
  let paths = '';
  items.forEach((d, i) => {
    const frac = d.value / total;
    const a2 = angle + frac * Math.PI * 2 - (items.length > 1 ? 0.012 : 0);
    const large = a2 - angle > Math.PI ? 1 : 0;
    const p = (rad, a) => `${(cx + rad * Math.cos(a)).toFixed(2)} ${(cy + rad * Math.sin(a)).toFixed(2)}`;
    const color = PALETTE[i % PALETTE.length];
    if (items.length === 1) {
      paths += `<circle cx="${cx}" cy="${cy}" r="${(r + inner) / 2}" fill="none" stroke="${color}" stroke-width="${r - inner}"><title>${esc(d.label)}: ${num(d.value)}</title></circle>`;
    } else {
      paths += `<path d="M ${p(r, angle)} A ${r} ${r} 0 ${large} 1 ${p(r, a2)} L ${p(inner, a2)} A ${inner} ${inner} 0 ${large} 0 ${p(inner, angle)} Z" fill="${color}"><title>${esc(d.label)}: ${num(d.value)} (${(frac * 100).toFixed(1)}%)</title></path>`;
    }
    angle += frac * Math.PI * 2;
  });
  const svg = `<svg viewBox="0 0 190 190" role="img">${paths}<text x="95" y="93" text-anchor="middle" style="font-size:18px;font-weight:600;fill:var(--text)">${num(total)}</text><text x="95" y="109" text-anchor="middle" style="font-size:10px">${esc(centerLabel)}</text></svg>`;
  return html`<div class="donut-wrap">${raw(svg)}<div class="legend">${items.map((d, i) => html`<div class="row"><span class="dot" style="background:${PALETTE[i % PALETTE.length]}"></span><span>${d.label}</span><span class="muted">${num(d.value)} (${((d.value / total) * 100).toFixed(0)}%)</span></div>`)}</div></div>`;
}


// ---------------------------------------------------------------- modern dashboard charts
// A small dark bubble follows the pointer over anything with data-tip="Title|line|line".
let tipEl = null;
function hideTip() { if (tipEl) { tipEl.remove(); tipEl = null; } }
function showTip(target) {
  if (!tipEl) { tipEl = document.createElement('div'); tipEl.className = 'chart-tip'; document.body.append(tipEl); }
  tipEl.replaceChildren(...target.dataset.tip.split('|').map((line, i) => {
    const row = document.createElement(i === 0 ? 'strong' : 'span');
    row.textContent = line;
    return row;
  }));
  tipEl.classList.add('on');
  const r = target.getBoundingClientRect(), t = tipEl.getBoundingClientRect();
  const left = Math.min(Math.max(8, r.left + r.width / 2 - t.width / 2), window.innerWidth - t.width - 8);
  const above = r.top - t.height - 10;
  tipEl.style.left = `${left}px`;
  tipEl.style.top = `${above < 8 ? r.bottom + 10 : above}px`;
  tipEl.classList.toggle('below', above < 8);
  tipEl.style.setProperty('--arrow', `${Math.min(Math.max(14, r.left + r.width / 2 - left), t.width - 14)}px`);
}
document.addEventListener('mouseover', (e) => {
  const t = e.target.closest && e.target.closest('[data-tip]');
  if (t) showTip(t); else hideTip();
});
document.addEventListener('scroll', hideTip, true);
window.addEventListener('hashchange', hideTip);
window.addEventListener('blur', hideTip);

const currencySign = () => money(0).replace(/[0-9.,]/g, '');
const axisMoney = (v) => currencySign() + short(v);
const smooth = (pts) => pts.reduce((d, p, i, a) => {
  if (!i) return `M ${p[0].toFixed(1)} ${p[1].toFixed(1)}`;
  const mx = (a[i - 1][0] + p[0]) / 2;
  return `${d} C ${mx.toFixed(1)} ${a[i - 1][1].toFixed(1)}, ${mx.toFixed(1)} ${p[1].toFixed(1)}, ${p[0].toFixed(1)} ${p[1].toFixed(1)}`;
}, '');

/** Smooth line with a column that lights up under the pointer. points: [{ tip, value }] */
export function lineChart(points) {
  if (points.length < 2) return html`<div class="empty">Not enough days to draw a line.</div>`;
  const W = 300, H = 100, top = 8;
  const max = Math.max(...points.map((p) => p.value), 1);
  const slot = W / (points.length - 1);
  const xy = points.map((p, i) => [i * slot, H - 6 - (p.value / max) * (H - top - 6)]);
  const line = smooth(xy);
  const hits = points.map((p, i) => `<rect class="hit" x="${(i * slot - slot / 2).toFixed(1)}" y="0" width="${slot.toFixed(1)}" height="${H}" data-tip="${esc(p.tip)}" data-open="${esc(p.open || '')}"/>`).join('');
  return raw(`<svg class="line-chart" viewBox="0 0 ${W} ${H}" preserveAspectRatio="none" role="img"><path class="area" d="${line} L ${W} ${H} L 0 ${H} Z"/><path class="stroke" d="${line}"/>${hits}</svg>`);
}

/** Weeks as columns, Monday to Sunday as rows, darker = more sales. days: [{ date, value, tip }] */
export function heatGrid(days) {
  if (!days.length) return html`<div class="empty">No days to show.</div>`;
  const max = Math.max(...days.map((d) => d.value), 1);
  const lead = (new Date(`${days[0].date}T00:00:00`).getDay() + 6) % 7;
  const names = ['Mon', 'Tue', 'Wed', 'Thu', 'Fri', 'Sat', 'Sun'];
  return html`<div class="heat">${names.map((n) => html`<span class="heat-day">${n}</span>`)}
    ${Array.from({ length: lead }, () => html`<i class="heat-cell blank"></i>`)}
    ${days.map((d) => html`<i class="heat-cell" style="--p:${d.value ? 18 + Math.round((d.value / max) * 72) : 8}%" data-tip="${d.tip}" data-open="${d.open || ''}"></i>`)}</div>`;
}

/** One bar split into shares, with a legend. parts: [{ label, value, tone }] */
export function splitBar(parts) {
  const total = parts.reduce((a, p) => a + p.value, 0) || 1;
  return html`<div class="split">${parts.map((p) => html`<div class="split-part ${p.tone}" style="flex:${p.value} 1 0" data-tip="${p.label}|${num(p.value)} (${Math.round((p.value / total) * 100)}%)" data-open="${p.open || ''}"><b>${Math.round((p.value / total) * 100)}%</b></div>`)}</div>
    <div class="split-legend">${parts.map((p) => html`<span data-open="${p.open || ''}"><i class="dot ${p.tone}"></i>${p.label}</span>`)}</div>`;
}

/** Column chart whose bars show a bubble on hover. data: [{ label, value, tip }] */
export function tipBars(data, labelFmt = (l) => l) {
  if (!data.length) return html`<div class="empty">No data for this period.</div>`;
  const W = 700, H = 250, L = 52, R = 6, T = 8, B = 26;
  const max = niceMax(Math.max(...data.map((d) => d.value), 0));
  const pw = W - L - R, ph = H - T - B, slot = pw / data.length;
  const bw = Math.max(3, Math.min(26, slot * 0.62));
  const every = Math.ceil(data.length / 14);
  let svg = `<svg class="tip-bars" viewBox="0 0 ${W} ${H}" role="img">`;
  for (let i = 0; i <= 4; i++) {
    const y = T + ph - (ph * i) / 4;
    svg += `<line class="grid" x1="${L}" x2="${W - R}" y1="${y}" y2="${y}"/><text x="${L - 8}" y="${y + 3}" text-anchor="end">${esc(axisMoney((max * i) / 4))}</text>`;
  }
  data.forEach((d, i) => {
    const h = (d.value / max) * ph, x = L + slot * i + (slot - bw) / 2;
    svg += `<g class="slot"><rect class="hit" x="${(L + slot * i).toFixed(1)}" y="${T}" width="${slot.toFixed(1)}" height="${ph}" data-tip="${esc(d.tip)}" data-open="${esc(d.open || '')}"/>`
      + `<rect class="bar" x="${x.toFixed(1)}" y="${(T + ph - h).toFixed(1)}" width="${bw.toFixed(1)}" height="${Math.max(h, d.value > 0 ? 3 : 0).toFixed(1)}" rx="${Math.min(7, bw / 2).toFixed(1)}"/></g>`;
    if (i % every === 0) svg += `<text x="${(x + bw / 2).toFixed(1)}" y="${H - 8}" text-anchor="middle">${esc(labelFmt(d.label))}</text>`;
  });
  return raw(`${svg}</svg>`);
}

/** Pie with small gaps and the share written inside each slice. data: [{ label, value }] */
export function pie(data, unit = '') {
  const items = data.filter((d) => d.value > 0);
  const total = items.reduce((a, d) => a + d.value, 0);
  if (!total) return html`<div class="empty">Nothing to show.</div>`;
  const cx = 100, cy = 100, r = 88;
  let angle = -Math.PI / 2, paths = '';
  items.forEach((d, i) => {
    const frac = d.value / total, a2 = angle + frac * Math.PI * 2;
    const pt = (rad, a) => `${(cx + rad * Math.cos(a)).toFixed(2)} ${(cy + rad * Math.sin(a)).toFixed(2)}`;
    const color = PALETTE[i % PALETTE.length];
    const tip = esc(`${d.label}|${num(d.value)} ${unit} (${(frac * 100).toFixed(1)}%)`);
    const open = esc(d.open || '');
    paths += items.length === 1
      ? `<circle class="slice" cx="${cx}" cy="${cy}" r="${r}" fill="${color}" data-tip="${tip}" data-open="${open}"/>`
      : `<path class="slice" d="M ${cx} ${cy} L ${pt(r, angle)} A ${r} ${r} 0 ${a2 - angle > Math.PI ? 1 : 0} 1 ${pt(r, a2)} Z" fill="${color}" data-tip="${tip}" data-open="${open}"/>`;
    if (frac >= 0.07) {
      const mid = (angle + a2) / 2;
      paths += `<text class="pct" x="${(cx + r * 0.62 * Math.cos(mid)).toFixed(1)}" y="${(cy + r * 0.62 * Math.sin(mid) + 4).toFixed(1)}" text-anchor="middle" fill="${DARK_SLICES.has(i % PALETTE.length) ? '#fff' : '#1c1b19'}">${Math.round(frac * 100)}%</text>`;
    }
    angle = a2;
  });
  return html`<div class="pie-wrap"><svg viewBox="0 0 200 200" role="img">${raw(paths)}</svg>
    <div class="pie-legend">${items.map((d, i) => html`<span data-open="${d.open || ''}"><i class="dot" style="background:${PALETTE[i % PALETTE.length]}"></i>${d.label}</span>`)}</div></div>`;
}

/** Vertical columns with the share on top and the name underneath. rows: [{ name, value, tip }] */
export function shareColumns(rows) {
  if (!rows.length) return html`<div class="empty">Nothing to show.</div>`;
  const total = rows.reduce((a, r) => a + r.value, 0) || 1, max = Math.max(...rows.map((r) => r.value), 1);
  return html`<div class="cols">${rows.map((r) => html`<div class="col" data-tip="${r.tip}" data-open="${r.open || ''}">
    <span class="col-pct">${Math.round((r.value / total) * 100)}%</span>
    <span class="col-bar" style="height:${Math.max(5, (r.value / max) * 72).toFixed(0)}%"></span>
    <span class="col-name">${r.name}</span></div>`)}</div>`;
}
