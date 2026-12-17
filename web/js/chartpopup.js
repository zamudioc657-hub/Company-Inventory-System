// A popup with the chart itself on top and its list underneath, split into sub-tabs. Pressing a part of the
// chart (a bar, a segment, a day) picks the matching tab. A part says what it stands for in data-open; that
// text is also the tab key. "all" is the default tab.
import { html, mount, $, $$ } from './util.js';
import { openModal } from './ui.js';

/**
 * title, tone ("dark" | "gold" | "grey" | "plain"), head (html above the chart), drawChart() -> html,
 * tabs [{ key, label }] (first one is "all"), active (key to show first),
 * labelOf(key) -> label for a part that has no tab yet (adds one), listFor(key, box) fills the list.
 */
export function chartPopup({ title, tone, head, drawChart, tabs, active = 'all', labelOf, listFor }) {
  let list = tabs.slice();
  let current = 'all';
  const popup = openModal({
    title,
    size: 'xwide',
    body: html`<div class="cp">
      <div class="hero-card ${tone} cp-hero">${head}<div class="hero-chart cp-chart"></div></div>
      <div class="seg cp-tabs" role="tablist"></div>
      <div class="cp-list"></div></div>`,
    buttons: [{ label: 'Close', onClick: (close) => close() }],
    onOpen: (el) => el.classList.add('middle'),
  });
  const root = popup.el;
  mount($('.cp-chart', root), drawChart());

  function show() {
    mount($('.cp-tabs', root), html`${list.map((t) => html`<button type="button" role="tab" class="${t.key === current ? 'active' : ''}" data-tab="${t.key}">${t.label}</button>`)}`);
    $$('.cp-chart [data-open]', root).forEach((e) => e.classList.toggle('sel', current !== 'all' && e.dataset.open === current));
    $('.cp-chart', root).classList.toggle('has-sel', current !== 'all');
    const box = document.createElement('div');
    $('.cp-list', root).replaceChildren(box);
    listFor(current, box);
  }

  function select(key) {
    if (!list.some((t) => t.key === key)) {
      const label = labelOf && labelOf(key);
      if (!label) return;
      list = [list[0], { key, label }];  // one extra tab for the part that was pressed
    }
    current = key;
    show();
  }

  root.addEventListener('click', (e) => {
    const tab = e.target.closest('[data-tab]');
    if (tab) { select(tab.dataset.tab); return; }
    const part = e.target.closest('.cp-chart [data-open]');
    if (part && part.dataset.open) select(part.dataset.open);
  });

  show();
  if (active !== 'all') select(active);
  return popup;
}
