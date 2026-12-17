// Picture cards shared by Categories and Inventory. The edit buttons live in .hover-actions and only show
// when the mouse is over the picture (see app.css).
import { html, raw, money, num, stockBadge } from './util.js';
import { icon } from './icons.js';

export const DEFAULT_PRODUCT_IMAGE = 'assets/default-product.svg';
export const DEFAULT_CATEGORY_IMAGE = 'assets/default-category.svg';

// one round button of the hover menu; `act` is read back from data-act
export const hoverButton = (act, title, iconName, extra = '') =>
  html`<button type="button" class="btn btn-sm btn-icon ${extra}" data-act="${act}" title="${title}" aria-label="${title}">${raw(icon(iconName))}</button>`;

// Stock against the minimum: the bar is the quantity, the notch is the minimum (at the middle until the
// quantity passes twice the minimum).
function levelBar(quantity, minimum) {
  const scale = Math.max(quantity, minimum * 2, 1);
  const percent = (n) => Math.max(0, Math.min(100, (n / scale) * 100));
  return html`<svg class="tile-level" viewBox="0 0 100 6" preserveAspectRatio="none" aria-hidden="true">
    <rect class="track" width="100" height="6"/><rect class="fill" width="${percent(quantity)}" height="6"/>
    ${minimum > 0 ? html`<rect class="mark" x="${percent(minimum)}" width="0.9" height="6"/>` : ''}</svg>`;
}

// actions: html with the hover buttons (empty when the person may only look)
export function productTile(p, actions = '') {
  const archived = p.status === 'archived';
  const state = archived ? 'dim' : { out_of_stock: 'oos', low_stock: 'low' }[p.stock_status] || '';
  return html`<article class="tile ${state}" data-id="${p.id}" tabindex="0">
    <header class="tile-head">
      <h3 class="tile-name" title="${p.name}">${p.name}</h3>
      <p class="tile-code"><span class="mono">${p.sku}</span>${p.category ? ` · ${p.category}` : ''}${p.subcategory ? ` › ${p.subcategory}` : ''}</p>
    </header>
    <div class="tile-pic">
      <img src="${p.image || DEFAULT_PRODUCT_IMAGE}" alt="" loading="lazy">
      ${actions ? html`<div class="hover-actions">${actions}</div>` : ''}
    </div>
    <div class="tile-stock">
      <div class="tile-stock-head"><span>Stock on hand</span>${archived ? html`<span class="badge muted">Archived</span>` : stockBadge(p.stock_status)}</div>
      <p class="tile-qty"><b>${num(p.quantity)}</b><span>${p.unit}</span></p>
    </div>
    ${levelBar(Number(p.quantity), Number(p.min_stock))}
    <dl class="tile-facts">
      <div><dt>Price</dt><dd>${money(p.selling_price)}</dd></div>
      <div><dt>Minimum</dt><dd>${num(p.min_stock)}</dd></div>
    </dl>
  </article>`;
}
