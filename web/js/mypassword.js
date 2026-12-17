import { get, post } from './api.js';
import { html, raw, mount, $ } from './util.js';
import { icon } from './icons.js';
import { formModal, toast } from './ui.js';



const pinInput = (name, label) => html`<div class="field"><label>${label} <span class="req">*</span></label>
  <input type="password" name="${name}" inputmode="numeric" pattern="[0-9]{4}" minlength="4" maxlength="4" autocomplete="one-time-code" required></div>`;

function setPinForm(hasPin, done) {
  formModal({
    title: hasPin ? 'Change my PIN' : 'Set my 4-digit PIN',
    size: 'narrow',
    submitLabel: 'Save PIN',
    body: html`<div class="field"><label>Your password <span class="req">*</span></label><input type="password" name="password" autocomplete="current-password" required></div>
      ${pinInput('pin', 'New PIN (4 numbers)')}${pinInput('repeat', 'Repeat the PIN')}`,
    onSubmit: async (v) => {
      if (v.pin !== v.repeat) throw new Error('The two PINs do not match.');
      await post('/api/me/pin', { password: v.password, pin: v.pin });
      toast('PIN saved.', 'ok');
      window.dispatchEvent(new Event('epfr:notices'));
      await done();
    },
  });
}

/** Draws PIN controls into `box`. */
export async function passwordSection(box) {
  const { has_pin: hasPin } = await get('/api/me/security');
  mount(box, html`<span>••••••••</span>
    <button class="btn btn-sm" type="button" data-act="pin">${raw(icon('key', 16))} ${hasPin ? 'Change PIN' : 'Set PIN'}</button>`);
  $('[data-act=pin]', box).addEventListener('click', () => setPinForm(hasPin, () => passwordSection(box)));
}
