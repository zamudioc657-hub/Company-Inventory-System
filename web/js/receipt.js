// Receipt template. The same markup is used on screen and for printing.
import { html, raw, money, dateTime } from './util.js';
import { app } from './state.js';
import { get } from './api.js';
import { openModal, printMarkup, toast } from './ui.js';
import { icon } from './icons.js';

export function receiptMarkup(sale, company) {
  const c = company || {};
  return html`
    <div class="receipt">
      <div class="logo"><img src="${app.logo}" alt=""></div>
      <h2>${c.company_name || 'El Paso Firing Range'}</h2>
      <div class="center-lines">
        ${c.company_address || ''}<br>
        ${c.company_phone || ''}${c.company_email ? ' | ' + c.company_email : ''}
        ${c.company_website ? html`<br>${c.company_website}` : ''}
        ${c.tax_id ? html`<br>Tax ID: ${c.tax_id}` : ''}
      </div>
      <hr>
      <div class="row"><span>Receipt No.</span><strong>${sale.receipt_no}</strong></div>
      <div class="row"><span>Transaction ID</span><span>${sale.transaction_no}</span></div>
      <div class="row"><span>Date / Time</span><span>${dateTime(sale.created_at)}</span></div>
      <div class="row"><span>Cashier</span><span>${sale.staff}</span></div>
      ${sale.member_name ? html`<div class="row"><span>${sale.customer_type === 'walkin' ? 'Walk-in' : 'Member'}</span><span>${sale.member_name} (${sale.member_no})</span></div>` : ''}
      ${sale.status === 'voided' ? html`<div class="void">*** VOIDED ***</div>` : ''}
      <hr>
      <div class="row head"><span>Item</span><span>Amount</span></div>
      ${[...sale.items, ...(sale.extras || [])].map((i) => html`<div class="line">
        <div class="name">${i.name}</div>
        <div class="row"><span>${i.quantity} x ${money(i.unit_price)}</span><span>${money(i.subtotal)}</span></div>
      </div>`)}
      <hr>
      <div class="row total"><span>TOTAL</span><span>${money(sale.total)}</span></div>
      <div class="row"><span>Payment Method</span><span>${sale.payment_method}</span></div>
      <div class="row"><span>Amount Received</span><span>${money(sale.amount_received)}</span></div>
      <div class="row"><span>Change</span><span>${money(sale.change)}</span></div>
      <div class="row pay-status${sale.balance > 0 || sale.status === 'voided' ? ' due' : ''}"><span>Payment Status</span><strong>${sale.payment_status.toUpperCase()}</strong></div>
      ${sale.balance > 0 ? html`<div class="row"><span>Amount Paid</span><span>${money(sale.amount_paid)}</span></div><div class="row total balance"><span>BALANCE</span><span>${money(sale.balance)}</span></div>` : ''}
      <hr>
      <div class="thanks">${c.receipt_footer || 'Thank you!'}</div>
    </div>`;
}

export function showReceipt(sale, company) {
  openModal({
    title: `Receipt ${sale.receipt_no}`,
    size: '',
    body: html`<div class="receipt-preview">${receiptMarkup(sale, company)}</div>`,
    buttons: [
      { label: 'Close', onClick: (close) => close() },
      { label: 'Print receipt', kind: 'btn-primary', onClick: () => printMarkup(receiptMarkup(sale, company)) },
    ],
  });
}

// Loads a sale by id and shows its receipt.
export async function openReceiptById(saleId) {
  try {
    const data = await get(`/api/receipts/${saleId}`);
    showReceipt(data.sale, data.company);
  } catch (e) {
    toast(e.message, 'bad');
  }
}

export const printIcon = raw(icon('print'));
