// Staff upload their daily sales report; admins see and download everything submitted.
import { get, post } from '../api.js';
import { app } from '../state.js';
import { html, raw, mount, $, dateOnly, dateTime, isoToday } from '../util.js';
import { icon } from '../icons.js';
import { toast, downloadUrl, formModal, openImageViewer, openModal } from '../ui.js';

const LATE_REASONS = ['No internet or power', 'The system or computer was not working', 'Busy day, closed the shift late', 'Absent or on leave', 'Forgot to submit', 'Waiting for sales to be verified', 'Other'];

const STATUS = { submitted: ['low', 'Waiting for review'], approved: ['ok', 'Approved'], rejected: ['out', 'Rejected'] };

const MAX_BYTES = 2 * 1024 * 1024;

// Who receives the report: Staff send to the Admin, an Admin sends to the Super Admin (the server enforces this).
const RECIPIENT = { staff: 'Admin', admin: 'Super Admin' };

const readBase64 = (file) => new Promise((resolve, reject) => {
  const reader = new FileReader();
  reader.onload = () => resolve(String(reader.result).split(',')[1]);
  reader.onerror = () => reject(new Error('The file could not be read.'));
  reader.readAsDataURL(file);
});

export async function render(container, query) {
  const canSubmit = app.can('reports.submit');
  const review = app.can('reports.review');
  const to = RECIPIENT[app.user.role];
  const mayDecide = (r) => review && r.status === 'submitted' && r.user_id !== app.user.id && (r.submitter_role !== 'admin' || app.user.role === 'super_admin');

  mount(container, html`
    <div class="page-head"><h1>${raw(icon('receipt'))} Report Submissions</h1></div>
    ${canSubmit ? html`<div class="card" id="s-card" style="margin-bottom:14px"><div class="card-head">Submit a daily sales report</div><div class="card-body">
      <form id="s-form">
        <div class="form-grid">
          <div class="field"><label>Sales date <span class="req">*</span></label><input type="date" name="date" value="${isoToday()}" max="${isoToday()}" required></div>
          <div class="field"><label>Report file <span class="req">*</span></label><div style="display:flex;gap:8px;align-items:center"><input type="file" name="file" accept=".pdf,.xlsx,.csv,.jpg,.jpeg,.png" required><button class="btn btn-sm btn-icon btn-danger hidden" type="button" id="s-clear" title="Remove file" aria-label="Remove file">&times;</button></div>
            <div class="hint">PDF, Excel (.xlsx), CSV, JPG or PNG, up to 2 MB.</div></div>
          <div class="field full"><label>Note${to ? ` to ${to}` : ''} (optional)</label><input type="text" name="note" maxlength="255"></div>
        </div>
        <div style="margin-top:10px;text-align:right"><button class="btn btn-primary" type="submit">${to ? `Submit to ${to}` : 'Submit report'}</button></div>
      </form></div></div>` : ''}
    <div id="s-notice"></div>
    <h2 class="section-title">${review ? 'Submitted reports' : 'My submitted reports'}</h2>
    <div class="card flush"><div class="card-body table-wrap" id="s-table"></div></div>`);

  let list = [];

  // results the staff member has not seen yet; shown once, then marked as seen
  const fresh = (await get('/api/staff-reports')).reports.filter((r) => r.user_id === app.user.id && !r.result_seen);
  if (fresh.length) {
    mount($('#s-notice', container), html`${fresh.map((r) => html`<div class="notice ${r.status === 'rejected' ? 'bad' : ''}">
      Your report for <strong>${dateOnly(r.report_date)}</strong> was <strong>${r.status}</strong> by ${r.reviewed_by}.
      ${r.review_reason ? ` Reason: ${r.review_reason}` : ''}${r.status === 'rejected' ? ' Correct it and submit it again above.' : ''}</div>`)}`);
    await post('/api/report-notices/seen');
    window.dispatchEvent(new Event('epfr:notices'));
  }

  async function load() {
    list = (await get('/api/staff-reports')).reports;
    mount($('#s-table', container), list.length ? html`<table class="list">
      <thead><tr><th>Sales date</th>${review ? html`<th>Staff</th>` : ''}<th>Submitted</th><th>File</th><th>Note</th><th>Status</th><th></th></tr></thead>
      <tbody>${list.map((r) => html`<tr data-row="${r.id}" class="${r.status === 'rejected' ? 'clickable' : ''}">
        <td>${dateOnly(r.report_date)}</td>${review ? html`<td>${r.staff}</td>` : ''}<td class="nowrap">${dateTime(r.submitted_at)}</td>
        <td>${r.file_type.toUpperCase()} <span class="muted">${Math.max(1, Math.round(r.file_size / 1024))} KB</span>
          <div class="sub ${r.date_check === 'matched' ? '' : 'muted'}">${r.date_check === 'matched' ? 'Date in the file matches the Sales date' : 'Date inside the file could not be read - check it yourself'}</div></td>
        <td>${r.note}${r.late_reason ? html`<div class="sub">Late: ${r.late_reason}</div>` : ''}${r.replaces_id ? html`<div class="sub muted">Correction of a rejected report</div>` : ''}</td>
        <td><span class="badge ${STATUS[r.status][0]}">${STATUS[r.status][1]}</span>
          ${r.reviewed_by ? html`<div class="sub muted">by ${r.reviewed_by}, ${dateTime(r.reviewed_at)}</div>` : ''}
          ${r.review_reason ? html`<div class="sub">Reason: ${r.review_reason}</div>` : ''}</td>
        <td class="actions">
          ${r.file_type === 'pdf' || r.file_type === 'csv' ? html`<a class="btn btn-sm" href="/api/staff-reports/${r.id}/file?view=1" target="_blank" rel="noopener">${raw(icon('eye'))} View</a>` : ''}
          ${r.file_type === 'png' || r.file_type === 'jpg' ? html`<button class="btn btn-sm" type="button" data-image="${r.id}">${raw(icon('eye'))} View</button>` : ''}
          ${canResubmit(r) ? html`<button class="btn btn-sm btn-success" type="button" data-resubmit="${r.id}">${raw(icon('restore'))} Resubmit</button>`
            : html`<button class="btn btn-sm" type="button" data-download="${r.id}">${raw(icon('download'))} Download</button>`}
          ${mayDecide(r) ? html`<button class="btn btn-sm btn-success" type="button" data-decide="approved" data-id="${r.id}">Approve</button>
            <button class="btn btn-sm btn-danger" type="button" data-decide="rejected" data-id="${r.id}">Reject</button>` : ''}
        </td>
      </tr>`)}</tbody></table>` : html`<div class="empty">No reports submitted yet.</div>`);
  }

  // my rejected report, as long as no newer one for that date is waiting or approved
  const canResubmit = (r) => canSubmit && r.status === 'rejected' && r.user_id === app.user.id &&
    !list.some((x) => x.user_id === r.user_id && x.report_date === r.report_date && x.status !== 'rejected');

  // points the user at the form with the date filled in and a green outline around it
  function resubmit(report) {
    const card = $('#s-card', container);
    $('#s-form', container).elements.date.value = report.report_date;
    card.classList.add('highlight');
    card.scrollIntoView({ behavior: 'smooth', block: 'start' });
    $('#s-form', container).elements.file.focus();
  }

  function rejectedDetails(r) {
    openModal({
      title: `Rejected report - ${dateOnly(r.report_date)}`,
      size: 'drawer',
      body: html`<dl class="kv">
        <dt>Sales date</dt><dd>${dateOnly(r.report_date)}</dd><dt>Staff</dt><dd>${r.staff}</dd>
        <dt>Submitted</dt><dd>${dateTime(r.submitted_at)}</dd><dt>File</dt><dd>${r.file_type.toUpperCase()}</dd>
        <dt>Note</dt><dd>${r.note || '-'}</dd>${r.late_reason ? html`<dt>Late because</dt><dd>${r.late_reason}</dd>` : ''}
        <dt>Rejected by</dt><dd>${r.reviewed_by}, ${dateTime(r.reviewed_at)}</dd>
        <dt>Reason</dt><dd><strong>${r.review_reason}</strong></dd></dl>`,
      buttons: [
        { label: 'Close', onClick: (close) => close() },
        ...(canResubmit(r) ? [{ label: 'Resubmit', kind: 'btn-success', onClick: (close) => { close(); resubmit(r); } }] : []),
      ],
    });
  }

  // asks why, then hands back the explanation ("" when the dialog is closed)
  function askLateReason(date) {
    return new Promise((resolve) => {
      let answer = '';
      formModal({
        title: `Late report - ${dateOnly(date)}`,
        size: 'narrow',
        submitLabel: 'Submit report',
        body: html`<p style="margin-top:0">This report is submitted after its sales date. Please explain why.</p>
          <div class="field"><label>Reason <span class="req">*</span></label><select name="choice" required><option value="">Choose...</option>${LATE_REASONS.map((x) => html`<option>${x}</option>`)}</select></div>
          <div class="field" style="margin-top:10px"><label>Explanation</label><input type="text" name="detail" maxlength="180" placeholder="Required if you chose Other"></div>`,
        onSubmit: async (v) => {
          if (v.choice === 'Other' && v.detail.trim().length < 5) throw new Error('Please type the explanation.');
          answer = [v.choice === 'Other' ? '' : v.choice, v.detail.trim()].filter(Boolean).join(' - ');
        },
        onClose: () => resolve(answer),
      });
    });
  }

  function decide(report, decision) {
    const reject = decision === 'rejected';
    formModal({
      title: `${reject ? 'Reject' : 'Approve'} report - ${report.staff}, ${dateOnly(report.report_date)}`,
      size: 'narrow',
      submitLabel: reject ? 'Reject report' : 'Approve report',
      body: html`<div class="field"><label>${reject ? 'Reason' : 'Note (optional)'} ${reject ? html`<span class="req">*</span>` : ''}</label>
        <input type="text" name="reason" maxlength="255" ${reject ? 'required' : ''}></div>`,
      onSubmit: async (v) => {
        await post(`/api/staff-reports/${report.id}/review`, { decision, reason: v.reason });
        toast(reject ? 'Report rejected.' : 'Report approved.', 'ok');
        window.dispatchEvent(new Event('epfr:notices'));
        await load();
      },
    });
  }

  $('#s-table', container).addEventListener('click', (e) => {
    const b = e.target.closest('[data-download]');
    if (b) downloadUrl(`/api/staff-reports/${b.dataset.download}/file`);
    const image = e.target.closest('[data-image]');
    if (image) openImageViewer(`/api/staff-reports/${image.dataset.image}/file?view=1`, 'Submitted report');
    const d = e.target.closest('[data-decide]');
    if (d) decide(list.find((r) => String(r.id) === d.dataset.id), d.dataset.decide);
    const again = e.target.closest('[data-resubmit]');
    if (again) resubmit(list.find((r) => String(r.id) === again.dataset.resubmit));
    const row = e.target.closest('tr.clickable');
    if (row && !e.target.closest('button, a')) rejectedDetails(list.find((r) => String(r.id) === row.dataset.row));
  });

  const form = $('#s-form', container);
  if (form) {
    const clear = $('#s-clear', form);
    form.elements.file.addEventListener('change', () => clear.classList.toggle('hidden', !form.elements.file.files.length));
    clear.addEventListener('click', () => { form.elements.file.value = ''; clear.classList.add('hidden'); });
    form.addEventListener('submit', async (e) => {
      e.preventDefault();
      const button = $('button[type=submit]', form);
      const file = form.elements.file.files[0];
      if (!file) return;
      if (file.size > MAX_BYTES) { toast('That file is larger than 2 MB.', 'bad'); return; }
      button.disabled = true;  // no double submission
      try {
        const date = form.elements.date.value;
        const correction = list.some((r) => r.user_id === app.user.id && r.report_date === date && r.status === 'rejected');
        let lateReason = '';
        if (date < isoToday() && !correction) {
          lateReason = await askLateReason(date);
          if (!lateReason) { button.disabled = false; return; }
        }
        await post('/api/staff-reports', { report_date: date, note: form.elements.note.value, late_reason: lateReason, data: await readBase64(file) });
        $('#s-card', container).classList.remove('highlight');
        toast(to ? `Report submitted to ${to}.` : 'Report submitted.', 'ok');
        form.elements.file.value = '';
        $('#s-clear', form).classList.add('hidden');
        form.elements.note.value = '';
        await load();
      } catch (err) { toast(err.message, 'bad'); }
      button.disabled = false;
    });
  }
  await load();
  const target = query && query.open ? $(`#s-table tr[data-row="${Number(query.open)}"]`, container) : null;
  if (target) {
    target.classList.add('flash');
    target.scrollIntoView({ block: 'center' });
  }
}
