// Internal chat. The open conversation is fetched every few seconds, so new messages, edits and
// "seen" marks appear without reloading.
// A conversation id ("peer"): 0 = Everyone, > 0 = private chat with that user, < 0 = group chat.
import { api, get, poll, post, put } from '../api.js';
import { app } from '../state.js';
import { html, raw, mount, $, dateTime, presence } from '../util.js';
import { icon } from '../icons.js';
import { toast, formModal, openModal, openImageViewer } from '../ui.js';

const POLL_MS = 3000;
const MAX_BYTES = 2 * 1024 * 1024;
const MAX_IMAGES = 3;

const dot = (online) => html`<span class="dot-status ${online ? 'on' : ''}" title="${online ? 'Online' : 'Offline'}"></span>`;
const clock = (s) => new Date(s.replace(' ', 'T')).toLocaleTimeString('en-US', { hour: 'numeric', minute: '2-digit' });
const isGroup = (id) => id <= 0;
const imageUrl = (id, n) => `/api/chat/messages/${id}/image?n=${n}&background=1`;

export const avatar = (photo, name) => (photo
  ? html`<img class="avatar" src="${photo}" alt="${name}">`
  : html`<span class="avatar ph">${raw(icon('user'))}</span>`);

// a green dot on the corner of the picture while the person is online (like Facebook)
const avatarOn = (photo, name, online) => html`<span class="avatar-wrap">${avatar(photo, name)}${online ? html`<i class="online-badge" title="Online"></i>` : ''}</span>`;

const groupAvatar = (c) => (c.photo ? avatar(c.photo, c.name) : html`<span class="avatar ph">${raw(icon('users'))}</span>`);

const readBase64 = (file) => new Promise((resolve, reject) => {
  const reader = new FileReader();
  reader.onload = () => resolve(String(reader.result).split(',')[1]);
  reader.onerror = () => reject(new Error('The picture could not be read.'));
  reader.readAsDataURL(file);
});

const pictures = (m) => (m.images ? html`<div class="chat-pictures">${Array.from({ length: m.images }, (_, n) =>
  html`<button type="button" class="chat-picture" data-zoom="${imageUrl(m.id, n)}" data-title="Picture from ${m.sender}"><img src="${imageUrl(m.id, n)}" alt="Picture"></button>`)}</div>` : '');

export async function render(container) {
  let peer = null;  // the open conversation
  let people = [];
  let messages = [];
  let lastReads = [];
  let shown = '';      // what is on screen, to redraw only when something changed
  let sideShown = '';
  let openMenu = null;  // conversation whose options menu is open
  let busy = false, version = 0;
  let msgMenu = null;   // message whose action menu is open
  let replyTo = null;   // message being answered
  let cursor = {}, acknowledged = '';
  const drafts = new Map();  // in memory only, for this chat page
  let highlight = null; // message outlined in green after a jump
  let pins = [];
  let mentionable = [];     // people who can be @mentioned in the open conversation
  let mentionChoices = [];  // suggestions shown while typing "@"
  let mentionIndex = 0;

  mount(container, html`
    <div class="page-head"><h1>${raw(icon('chat'))} Chat</h1></div>
    <div class="chat">
      <div class="card chat-list">
        <button type="button" class="btn btn-primary new-group" id="c-new">${raw(icon('plus'))} New group</button>
        <div class="chat-people" id="c-people"></div>
      </div>
      <div class="card chat-main">
        <div class="card-head" id="c-title"></div>
        <button type="button" class="chat-pinbar hidden" id="c-pinbar"></button>
        <div id="c-history" class="actions hidden"></div>
        <div class="muted hidden" role="status" id="c-sync">Connection interrupted. Retrying...</div>
        <div class="chat-log" id="c-log"></div>
        <div class="chat-replying hidden" id="c-reply"><span></span><button type="button" class="btn btn-sm btn-icon" title="Cancel reply">&times;</button></div>
        <div class="mention-pop hidden" id="c-mention" role="listbox" aria-label="Mention someone"></div>
        <form class="chat-form" id="c-form">
          <label class="btn btn-icon" title="Send up to 3 pictures">${raw(icon('image'))}<input type="file" name="picture" multiple accept="image/png,image/jpeg,image/gif,image/webp" class="hidden"></label>
          <span class="chat-file hidden" id="c-file"><span></span><button type="button" class="btn btn-sm btn-icon" title="Remove picture">&times;</button></span>
          <input type="text" name="body" maxlength="1000" placeholder="Type a message..." autocomplete="off" aria-label="Message">
          <button class="btn btn-primary send" type="submit" title="Send" aria-label="Send">${raw(icon('send', 17))}</button>
        </form>
      </div>
      <div class="card chat-side hidden" id="c-side"></div>
    </div>`);
  const log = $('#c-log', container);
  const side = $('#c-side', container);
  const form = $('#c-form', container);
  const alive = () => document.body.contains(log);
  const current = () => people.find((p) => p.id === peer);
  const fail = (e) => toast(e.message, 'bad');

  // ---------------------------------------------------------------- options (menu and side bar share them)
  function options(c, inSide = false) {
    const item = (act, label) => html`<button type="button" data-act="${act}">${label}</button>`;
    return html`
      ${item(c.pinned ? 'unpin' : 'pin', c.pinned ? 'Unpin' : 'Pin')}
      ${item('read', 'Mark as read')}
      ${item('unread', 'Mark as unread')}
      ${isGroup(c.id) ? html`
        ${inSide ? '' : item('add-people', 'Add people')}
        ${item('group-name', 'Change group name')}
        <label class="menu-file">Change group photo<input type="file" data-group-photo="${c.id}" accept="image/png,image/jpeg,image/gif,image/webp" class="hidden"></label>
        ${c.photo ? item('group-photo-remove', 'Remove group photo') : ''}
        ${item('leave', 'Leave the group')}`
    : html`${item('new-group-with', `Create group chat with ${c.name}`)}${inSide ? '' : item('add-people-new', 'Add people')}${item('profile', 'View profile')}`}`;
  }

  // a group picture opens large when there is one; private chats go to the person's profile instead
  const groupPicture = (c) => (c.photo
    ? html`<button type="button" class="linklike" data-group-view title="View group photo">${groupAvatar(c)}</button>`
    : groupAvatar(c));

  // the icon row at the top of the side bar
  const tools = (c) => html`<div class="side-actions">${[
    ['search', 'search', 'Search in chat'], ['pins', 'pin', 'Pinned messages'], ['photos', 'image', 'Shared photos'],
    [isGroup(c.id) ? 'add-people' : 'add-people-new', 'users', 'Add people'], ['nicknames', 'edit', 'Nicknames'],
  ].map(([act, name, label]) => html`<button type="button" data-act="${act}"><span class="act-ico">${raw(icon(name, 16))}</span>${label}</button>`)}</div>`;

  const pinText = (m) => `${m.sender}: ${m.body || 'Picture'}`;

  function drawPinbar() {
    const bar = $('#c-pinbar', container);
    bar.classList.toggle('hidden', !pins.length || peer === null);
    if (pins.length) mount(bar, html`${raw(icon('pin', 15))}<span>${pinText(pins[0])}</span>${pins.length > 1 ? html`<b>${pins.length} pinned</b>` : ''}`);
  }
  function drawPeople() {
    mount($('#c-people', container), html`${people.map((p) => html`
      <div class="chat-person ${p.id === peer ? 'active' : ''}" data-peer="${p.id}" role="button" tabindex="0">
        ${p.id > 0 ? html`<a href="#/user?id=${p.id}" title="Open profile">${avatarOn(p.photo, p.name, p.online)}</a>` : groupAvatar(p)}
        <span class="chat-who"><span>${p.pinned ? html`<span class="pin-ico" title="Pinned">${raw(icon('pin', 13))}</span> ` : ''}<strong>${p.name}</strong>
          ${p.unread && p.id !== peer ? html` <span class="badge out">${p.unread}</span>` : p.marked_unread ? html` <span class="badge out">&bull;</span>` : ''}</span>
          <span class="sub muted">${p.last_message ? p.last_message.slice(0, 34) : p.role}</span>
          ${p.id > 0 ? html`<span class="sub muted">${dot(p.online)}${presence(p.online, p.last_seen)}</span>` : ''}</span>
        <button type="button" class="chat-dots" data-menu="${p.id}" title="Options" aria-label="Options">&#8942;</button>
        ${openMenu === p.id ? html`<div class="usermenu chat-menu">${options(p)}</div>` : ''}
      </div>`)}`);
    const c = current();
    const title = $('#c-title', container);
    mount(title, !c ? '' : c.id > 0
      ? html`<a href="#/user?id=${c.id}">${avatarOn(c.photo, c.name, c.online)}</a> <div class="who-block"><div><a href="#/user?id=${c.id}">${c.name}</a> <span class="muted">${c.role} · ${presence(c.online, c.last_seen)}</span></div>${c.phone ? html`<a class="chat-phone" href="tel:${c.phone}" title="Call">&#9742; ${c.phone}</a>` : ''}</div>`
      : html`${groupPicture(c)} <button type="button" class="linklike" data-group-rename title="Change group name">${c.name}</button> <span class="muted">${c.role}</span>`);
  }

  async function drawSide(extra, request) {
    const asked = peer;
    side.classList.toggle('hidden', asked === null);
    $('.chat', container).classList.toggle('with-side', asked !== null);
    if (asked === null) { sideShown = ''; return; }
    const data = await poll('/api/chat/participants', { with: asked, ...extra });
    const c = current();
    if (!c || request !== version || peer !== asked || !alive()) return;
    const members = data.participants;
    const names = members.map((m) => ({ id: m.id, name: m.nickname || m.real_name, photo: m.photo }));
    if (JSON.stringify(names) !== JSON.stringify(mentionable)) {
      mentionable = names;
      shown = '';
      drawMessages(lastReads);
    }
    const state = JSON.stringify([members.map((m) => [m.id, m.nickname, m.real_name, m.photo, presence(m.online, m.last_seen)]), c, data.can_remove, pins.map((p) => [p.id, p.body])]);
    if (state === sideShown) return;
    sideShown = state;
    mount(side, html`
      <div class="side-top">${c.id > 0 ? html`<a href="#/user?id=${c.id}" title="Open profile">${avatarOn(c.photo, c.name, c.online)}</a>` : groupPicture(c)}
        ${c.id > 0 ? html`<strong><a href="#/user?id=${c.id}" title="Open profile">${c.name}</a></strong>` : html`<strong><button type="button" class="linklike" data-group-rename title="Change group name">${c.name}</button></strong>`}
        ${c.id > 0 ? html`<span class="sub muted">${dot(c.online)}${presence(c.online, c.last_seen)}</span>${c.phone ? html`<a class="sub chat-phone" href="tel:${c.phone}">&#9742; ${c.phone}</a>` : ''}` : ''}</div>
      ${tools(c)}
      <div class="side-options">${options(c, true)}</div>
      <div class="side-title">Pinned messages (${pins.length})</div>
      ${pins.length ? pins.slice(0, 5).map((p) => html`<button type="button" class="side-pin" data-jump="${p.id}">${pinText(p)}</button>`) : html`<div class="muted side-none">None yet.</div>`}
      <div class="side-title">Members (${members.length})</div>
      ${members.map((m) => html`<div class="side-member">
        <a href="#/user?id=${m.id}" title="Open profile">${avatarOn(m.photo, m.real_name, m.online)}</a>
        <span class="chat-who"><a href="#/user?id=${m.id}">${m.nickname || m.real_name}${m.id === app.user.id ? ' (you)' : ''}</a>
          <span class="sub muted">${dot(m.online)}${presence(m.online, m.last_seen)}</span></span>
        ${data.can_remove && m.id !== app.user.id ? html`<button type="button" class="chat-dots" data-remove-member="${m.id}" data-name="${m.real_name}" title="Remove from group">&times;</button>` : ''}
      </div>`)}`);
  }

  // ---------------------------------------------------------------- @mentions
  // Wraps "@Name", "@everyone" and "@all" in a highlight; every other character stays escaped plain text.
  function withMentions(text) {
    const names = mentionable.map((n) => n.name);
    if (isGroup(peer)) names.push('everyone', 'all');
    if (!names.length || !text.includes('@')) return text;
    names.sort((a, b) => b.length - a.length);
    const re = new RegExp(`(?<!\\w)(@(?:${names.map((n) => n.replace(/[.*+?^${}()|[\]\\]/g, '\\$&')).join('|')}))(?!\\w)`, 'gi');
    return text.split(re).map((part, i) => (i % 2 ? html`<span class="mention">${part}</span>` : part));
  }

  const mentionBox = () => $('#c-mention', container);
  function closeMentions() { mentionChoices = []; mentionBox().classList.add('hidden'); }

  function suggestMentions(input) {
    const before = input.value.slice(0, input.selectionStart);
    const found = /(?<!\S)@([^@]{0,30})$/.exec(before);
    if (!found) { closeMentions(); return; }
    const q = found[1].toLowerCase();
    const options = mentionable.filter((n) => n.id !== app.user.id).map((n) => ({ name: n.name, photo: n.photo }));
    if (isGroup(peer)) options.unshift({ name: 'everyone', note: 'Notify all members' }, { name: 'all', note: 'Notify all members' });
    mentionChoices = options.filter((o) => o.name.toLowerCase().split(' ').some((w) => w.startsWith(q)) || o.name.toLowerCase().startsWith(q)).slice(0, 6);
    mentionIndex = 0;
    drawMentions();
  }

  function drawMentions() {
    const box = mentionBox();
    box.classList.toggle('hidden', !mentionChoices.length);
    mount(box, html`${mentionChoices.map((o, i) => html`<button type="button" class="${i === mentionIndex ? 'on' : ''}" data-mention="${i}">
      ${o.note ? html`<span class="avatar ph">@</span>` : avatar(o.photo, o.name)}<span>${o.name}${o.note ? html` <small class="muted">${o.note}</small>` : ''}</span></button>`)}`);
  }

  function pickMention(i) {
    const input = form.elements.body;
    const choice = mentionChoices[i];
    if (!choice) return;
    const caret = input.selectionStart;
    const start = input.value.slice(0, caret).search(/(?<!\S)@[^@]{0,30}$/);
    input.value = `${input.value.slice(0, start)}@${choice.name} ${input.value.slice(caret)}`;
    const at = start + choice.name.length + 2;
    input.setSelectionRange(at, at);
    input.focus();
    closeMentions();
  }

  // ---------------------------------------------------------------- messages
  // Group: the pictures of everyone who read up to that message, under it (like Messenger).
  // Private chat: "Seen at <time>" under my newest message. Both open the details.
  function seenMarks(message, reads, newest) {
    if (!isGroup(peer)) {
      // The mark sits under the newest message of the thread, whoever sent it, so the other person's
      // face and their latest look at this chat are always visible.
      if (!newest || message.id !== newest.id) return '';
      const mine = message.sender_id === app.user.id;
      const r = mine ? reads.find((x) => x.last_read_id >= message.id) : reads[0];
      if (!r) return mine ? html`<div class="chat-seen">Sent</div>` : '';
      // an edit after the last time they looked: they have not seen the new text yet
      const text = mine && message.edited_at && r.read_at && r.read_at < message.edited_at ? `Edited at ${clock(message.edited_at)} · not seen yet`
        : r.read_at ? `${mine ? 'Seen' : 'Last opened this chat'} at ${clock(r.read_at)}${mine && message.edited_at ? ' (after the edit)' : ''}` : 'Seen';
      return html`<button type="button" class="chat-seen with-face" data-seen="${r.user_id}" title="Seen by ${r.name}">${avatar(r.photo, r.name)}<span>${text}</span></button>`;
    }
    const next = messages[messages.indexOf(message) + 1];
    const here = reads.filter((r) => r.last_read_id >= message.id && (!next || r.last_read_id < next.id));
    return here.length ? html`<div class="chat-seen-faces">${here.map((r) => html`<button type="button" data-seen="${r.user_id}" title="Seen by ${r.name}">${avatar(r.photo, r.name)}</button>`)}</div>` : '';
  }

  function drawMessages(reads) {
    const state = JSON.stringify([messages, reads, msgMenu, highlight]);
    if (state === shown) return;
    const atBottom = !shown || log.scrollHeight - log.scrollTop - log.clientHeight < 80;
    shown = state;
    lastReads = reads;
    const newest = [...messages].reverse().find((m) => !m.system);
    mount(log, html`${messages.map((m) => {
      const mine = m.sender_id === app.user.id;
      if (m.system) return html`<div class="chat-system">${mine ? 'You' : m.sender} ${m.body}<span>${dateTime(m.created_at)}</span></div>${seenMarks(m, reads, newest)}`;
      const act = (name, label) => html`<button type="button" data-msg-act="${name}">${label}</button>`;
      const dots = html`<span class="msg-actions">
        <button type="button" class="chat-dots" data-msg-menu="${m.id}" title="Message options" aria-label="Message options">&#8942;</button>
        ${msgMenu === m.id ? html`<div class="usermenu msg-menu ${mine ? 'left' : ''}">
          ${m.removed ? '' : html`${act('reply', 'Reply')}${act('forward', 'Forward')}${act('pin', m.pinned ? 'Unpin' : 'Pin')}${m.can_edit ? act('edit', 'Edit') : ''}`}
          ${act('remove', 'Remove')}</div>` : ''}</span>`;
      return html`<div class="chat-item ${mine ? 'mine' : ''} ${highlight === m.id ? 'flash-msg' : ''}" data-message="${m.id}">
        ${mine ? dots : html`<a href="#/user?id=${m.sender_id}" title="Open profile">${avatar(m.sender_photo, m.sender)}</a>`}
        <div class="chat-msg ${m.removed ? 'removed' : ''}">
          <div class="chat-meta">${m.pinned ? html`<span title="Pinned">&#128204;</span> ` : ''}${mine ? 'You' : html`<a href="#/user?id=${m.sender_id}">${m.sender}</a>`} &middot; ${dateTime(m.created_at)}${m.edited && !m.removed ? ' · Edited' : ''}${m.forwarded && !m.removed ? ' · Forwarded' : ''}</div>
          ${m.removed ? html`<div class="chat-text">${mine ? 'You' : m.sender} removed a message</div>` : html`
            ${m.reply_to ? html`<button type="button" class="chat-quote" data-jump="${m.reply_to}"><strong>${m.reply_sender}</strong> ${m.reply_body || 'Picture'}</button>` : ''}
            ${pictures(m)}
            ${m.body ? html`<div class="chat-text">${withMentions(m.body)}</div>` : ''}`}
        </div>
        ${mine ? html`<a href="#/user?id=${m.sender_id}" title="My profile">${avatar(m.sender_photo, m.sender)}</a>` : dots}
      </div>${seenMarks(m, reads, newest)}`;
    })}`);    if (atBottom) log.scrollTop = log.scrollHeight;
  }

  function seenDetails(userId) {
    const r = lastReads.find((x) => x.user_id === userId);
    if (!r) return;
    const read = [...messages].reverse().find((m) => !m.system && m.id <= r.last_read_id);
    openModal({
      title: `Seen by ${r.name}`,
      size: 'narrow',
      body: html`<div class="popup-person"><dl class="kv">
        <dt>Name</dt><dd>${r.name}</dd>
        <dt>Seen at</dt><dd>${r.read_at ? dateTime(r.read_at) : 'Time not recorded (read before this was tracked)'}</dd>
        <dt>Last message seen</dt><dd>${read ? read.body || 'A picture' : '-'}${read ? html`<div class="sub muted">from ${read.sender}, ${dateTime(read.created_at)}</div>` : ''}</dd></dl>
        <div class="popup-photo">${avatar(r.photo, r.name)}</div></div>`,
      buttons: [
        { label: 'Close', onClick: (close) => close() },
        { label: 'View profile', kind: 'btn-primary', onClick: (close) => { close(); location.hash = `#/user?id=${userId}`; } },
      ],
    });
  }

  const historyBar = $('#c-history', container);
  const sync = $('#c-sync', container);
  function historyControls(data) {
    const browsing = !cursor.catchUp && (cursor.before || cursor.from);
    historyBar.classList.toggle('hidden', !data.has_older && !data.has_newer && !browsing);
    mount(historyBar, html`
      ${data.has_older ? html`<button class="btn btn-sm" data-direction="older">Older messages</button>` : ''}
      ${data.has_newer ? html`<button class="btn btn-sm" data-direction="newer">Newer messages</button>` : ''}
      ${browsing ? html`<button class="btn btn-sm" data-direction="resume">Resume chat</button>` : ''}`);
  }
  historyBar.addEventListener('click', async (e) => {
    const direction = e.target.closest('[data-direction]')?.dataset.direction;
    if (!direction) return;
    cursor = direction === 'older' ? { before: messages[0].id }
      : direction === 'newer' && !cursor.catchUp ? { from: messages.at(-1).id + 1 } : {};
    await refresh(false);
    log.scrollTop = direction === 'newer' ? 0 : log.scrollHeight;
  });

  // User actions supersede a poll. A delayed response cannot repaint a newer view.
  async function refresh(background) {
    if (!alive() || (background && (busy || document.hidden))) return;
    const request = ++version;
    busy = true;
    const asked = peer;
    const currentRequest = () => request === version && asked === peer && alive();
    const extra = background ? { background: 1 } : {};
    try {
      const { catchUp, ...range } = cursor;
      const [data, contacts, pinned] = await Promise.all([
        asked === null ? null : poll('/api/chat/messages', { with: asked, window: 1, ...range, ...extra }),
        poll('/api/chat/conversations', extra),
        asked === null ? null : poll('/api/chat/pins', { with: asked, ...extra }),
      ]);
      if (!currentRequest()) return;
      people = contacts.conversations;
      if (!background || openMenu === null) drawPeople();
      pins = pinned?.messages || [];
      drawPinbar();
      if (data) {
        messages = data.messages;
        drawMessages(data.reads);
        historyControls(data);
        const last = messages.at(-1);
        const stamp = last && JSON.stringify([last.id, messages.map((m) => m.edited_at)]);
        if (last && !cursor.before && !cursor.from && !document.hidden && stamp !== acknowledged) {
          await api('POST', `/api/chat/messages/${last.id}/seen?with=${asked}&background=1`, {}, AbortSignal.timeout(15000));
          if (!currentRequest()) return;
          acknowledged = stamp;
          // Keep this page still while the user catches up with a large backlog.
          if (data.has_newer) {
            cursor = { from: messages[0].id, catchUp: true };
            historyControls(data);
          }
          window.dispatchEvent(new Event('epfr:notices'));
        }
      }
      await drawSide(extra, request);
      if (currentRequest()) sync.classList.add('hidden');
    } catch (e) {
      if (!currentRequest()) return;
      if (asked !== null && (e.status === 403 || e.status === 404)) {
        await open(null, true);
        return;
      }
      sync.classList.remove('hidden');
      if (!background) fail(e);
    } finally {
      if (request === version) busy = false;
    }
  }

  async function changed() {
    shown = '';
    sideShown = '';
    await refresh(false);
  }

  async function open(id, revoked = false) {
    if (id !== peer) {
      const input = form.elements.body;
      const files = chosen();
      if (peer !== null && !revoked && (input.value || files.length || replyTo))
        drafts.set(peer, { text: input.value, files, reply: replyTo });
      else drafts.delete(peer);
      const draft = drafts.get(id);
      drafts.delete(id);
      input.value = draft?.text || '';
      clearFile();
      if (draft?.files.length) {
        const transfer = new DataTransfer();
        draft.files.forEach((file) => transfer.items.add(file));
        form.elements.picture.files = transfer.files;
        drawFile();
      }
      setReply(draft?.reply || null);
    }
    peer = id;
    messages = [];
    pins = [];
    cursor = {};
    acknowledged = '';
    historyBar.classList.add('hidden');
    side.textContent = '';
    msgMenu = null;
    highlight = null;
    drawPinbar();
    shown = '';
    sideShown = '';
    log.textContent = id === null ? 'Choose a conversation.' : '';
    closeMentions();
    mentionable = [];
    drawPeople();
    await refresh(false);
    log.scrollTop = log.scrollHeight;
  }

  // ---------------------------------------------------------------- jump, reply, forward, remove
  function setReply(m) {
    replyTo = m;
    const box = $('#c-reply', container);
    box.classList.toggle('hidden', !m);
    $('span', box).textContent = m ? `Replying to ${m.sender_id === app.user.id ? 'yourself' : m.sender}: ${m.body || 'Picture'}` : '';
  }

  const closeModals = () => document.querySelectorAll('.overlay [data-close]').forEach((b) => b.click());

  // scrolls to a message and outlines it in green for a moment
  async function jump(id) {
    closeModals();
    if (!messages.some((m) => m.id === id)) { cursor = { from: id }; await refresh(false); }
    if (!messages.some((m) => m.id === id)) { toast('That message is no longer available.', 'bad'); return; }
    highlight = id;
    drawMessages(lastReads);
    const item = $(`[data-message="${id}"]`, log);
    if (item) item.scrollIntoView({ block: 'center' });
    setTimeout(() => { if (highlight === id && alive()) { highlight = null; drawMessages(lastReads); } }, 3500);
  }

  async function forwardMessage(m) {
    const targets = people.filter((p) => p.id !== peer);
    formModal({
      title: 'Forward message',
      size: 'narrow',
      submitLabel: 'Forward',
      body: html`<p class="muted" style="margin-top:0">${m.body || 'Picture'}</p>
        <div class="popup-list">${targets.map((p) => html`<label class="pick-row"><input type="radio" name="to" value="${p.id}" required> ${p.name} <span class="muted">${p.role}</span></label>`)}</div>`,
      onSubmit: async (v) => {
        await post('/api/chat/forward', { message_id: m.id, to: Number(v.to) });
        toast('Message forwarded.', 'ok');
        await changed();
      },
    });
  }

  function removeMessage(m) {
    const run = async (close, scope) => {
      close();
      try { await post('/api/chat/remove', { message_id: m.id, scope }); await changed(); } catch (e) { fail(e); }
    };
    const everyone = m.sender_id === app.user.id && !m.removed;
    openModal({
      title: 'Remove message',
      size: 'narrow',
      body: html`<p style="margin:0">${everyone ? '"Remove for everyone" hides it from all people in this chat. "Remove for you" hides it only from you.'
        : 'This hides the message only from you. Other people in the chat still see it.'}</p>`,
      buttons: [
        { label: 'Cancel', onClick: (close) => close() },
        { label: 'Remove for you', onClick: (close) => run(close, 'me') },
        ...(everyone ? [{ label: 'Remove for everyone', kind: 'btn-danger', onClick: (close) => run(close, 'everyone') }] : []),
      ],
    });
  }

  function editMessage(m) {
    formModal({
      title: 'Edit message',
      submitLabel: 'Save',
      body: html`<div class="field"><label>Message</label><input type="text" name="body" maxlength="1000" value="${m.body}" required></div>`,
      onSubmit: async (v) => { await put(`/api/chat/messages/${m.id}`, v); await changed(); },
    });
  }

  function showMessageMenu(id) {
    msgMenu = msgMenu === id ? null : id;
    drawMessages(lastReads);
  }

  async function messageAction(m, action) {
    showMessageMenu(m.id);  // closes it
    if (action === 'reply') { setReply(m); form.elements.body.focus(); return; }
    if (action === 'forward') { await forwardMessage(m); return; }
    if (action === 'edit') { editMessage(m); return; }
    if (action === 'remove') { removeMessage(m); return; }
    await post('/api/chat/pins', { message_id: m.id, pinned: !m.pinned });
    await changed();
  }

  function leaveGroup(id) {
    const c = people.find((p) => p.id === id);
    openModal({
      title: 'Leave the group',
      size: 'narrow',
      body: html`<p style="margin:0">Leave <strong>${c.name}</strong>? You will no longer see its messages until someone adds you again.</p>`,
      buttons: [
        { label: 'Cancel', onClick: (close) => close() },
        { label: 'Leave', kind: 'btn-danger', onClick: async (close) => {
          close();
          try {
            await post('/api/chat/leave', { with: id });
            ++version;
            busy = false;
            people = (await get('/api/chat/conversations')).conversations;
            if (id === peer) await open(people.length ? people[0].id : null);
            else drawPeople();
          } catch (e) { fail(e); }
        } },
      ],
    });
  }

  // ---------------------------------------------------------------- lists opened from the side bar
  const resultRows = (list) => (list.length ? html`${list.map((m) => html`<div class="found" data-jump="${m.id}" role="button" tabindex="0" title="Go to this message">
      <strong>${m.sender}</strong> <span class="muted">${dateTime(m.created_at)}</span>
      ${m.body ? html`<div class="chat-text">${m.body}</div>` : ''}${pictures(m)}</div>`)}` : html`<div class="empty">Nothing found.</div>`);

  // clicking a result closes the popup and goes to that message
  const jumpOnClick = (modal) => modal.el.addEventListener('click', (e) => {
    const found = e.target.closest('[data-jump]');
    if (found && !e.target.closest('[data-zoom]')) jump(Number(found.dataset.jump)).catch(fail);
  });

  function listModal(title, body) {
    jumpOnClick(openModal({ title, body, buttons: [{ label: 'Close', onClick: (close) => close() }] }));
  }

  function searchHistory(id) {
    const modal = openModal({
      title: 'Search history',
      body: html`<div class="field"><input type="search" id="s-text" maxlength="100" placeholder="Type at least 2 characters and press Enter"></div><div class="popup-list" id="s-results"></div>`,
      buttons: [{ label: 'Close', onClick: (close) => close() }],
    });
    jumpOnClick(modal);
    $('#s-text', modal.el).addEventListener('keydown', async (e) => {
      if (e.key !== 'Enter') return;
      try { mount($('#s-results', modal.el), resultRows((await get('/api/chat/search', { with: id, q: e.target.value })).messages)); } catch (err) { fail(err); }
    });
  }

  async function pinnedList(id) {
    const list = (await get('/api/chat/pins', { with: id })).messages;
    listModal('Pinned messages', html`<div class="popup-list">${resultRows(list)}</div>`);
  }

  async function photoList(id) {
    const list = (await get('/api/chat/photos', { with: id })).messages;
    listModal('Photos', list.length ? html`<div class="popup-list chat-pictures">${list.map((m) => pictures(m))}</div>` : html`<div class="empty">No photos yet.</div>`);
  }

  // ---------------------------------------------------------------- groups
  const peopleBoxes = (list, chosen = []) => html`<div class="popup-list">${list.map((x) => html`<label class="pick-row">
      <input type="checkbox" name="u${x.id}" ${chosen.includes(x.id) ? 'checked' : ''}> ${x.name} <span class="muted">${x.role}</span></label>`)}</div>`;

  function newGroup(preselected = []) {
    const users = people.filter((p) => p.id > 0);
    formModal({
      title: 'New group chat',
      size: 'narrow',
      submitLabel: 'Create group',
      body: html`<div class="field"><label>Group name <span class="req">*</span></label><input type="text" name="name" maxlength="60" required></div>
        <p style="margin:10px 0 4px"><strong>Members</strong></p>${peopleBoxes(users, preselected)}`,
      onSubmit: async (v) => {
        const members = users.filter((x) => v[`u${x.id}`]).map((x) => x.id);
        const saved = await post('/api/chat/groups', { name: v.name, members });
        ++version;
        busy = false;
        people = (await get('/api/chat/conversations')).conversations;
        await open(saved.id);
      },
    });
  }

  async function addPeople(id) {
    const users = (await get('/api/chat/outside', { with: id })).users;
    if (!users.length) { toast('Everyone is already in this group.', 'ok'); return; }
    formModal({
      title: 'Add people',
      size: 'narrow',
      submitLabel: 'Add',
      body: peopleBoxes(users),
      onSubmit: async (v) => {
        const picked = users.filter((x) => v[`u${x.id}`]);
        if (!picked.length) throw new Error('Choose at least one person.');
        for (const x of picked) await post('/api/chat/members', { with: id, user_id: x.id, member: true });
        await changed();
      },
    });
  }

  function removeMember(userId, name) {
    const group = peer;
    openModal({
      title: 'Remove from group',
      size: 'narrow',
      body: html`<p style="margin:0">Remove <strong>${name}</strong> from this group chat? They will no longer see its messages until added again.</p>`,
      buttons: [
        { label: 'Cancel', onClick: (close) => close() },
        { label: 'Remove', kind: 'btn-danger', onClick: async (close) => {
          close();
          try { await post('/api/chat/members', { with: group, user_id: userId, member: false }); await changed(); } catch (e) { fail(e); }
        } },
      ],
    });
  }

  const saveGroup = async (id, body) => {
    try { await post('/api/chat/group', { with: id, ...body }); await changed(); } catch (e) { fail(e); }
  };

  function renameGroup(c) {
    formModal({
      title: 'Change group name',
      size: 'narrow',
      body: html`<div class="field"><label>Group name</label><input type="text" name="name" maxlength="60" value="${c.name}" required></div>`,
      onSubmit: async (v) => { await post('/api/chat/group', { with: c.id, name: v.name }); await changed(); },
    });
  }

  async function nicknames(id) {
    const list = (await get('/api/chat/participants', { with: id })).participants;
    const save = (userId, nickname) => post('/api/chat/nickname', { with: id, user_id: userId, nickname });
    const modal = formModal({
      title: 'Nicknames',
      submitLabel: 'Save',
      body: html`<p class="muted" style="margin-top:0">Everyone in this chat sees these nicknames.</p>
        ${list.map((p) => html`<div class="field nick-row">${avatar(p.photo, p.real_name)}<label>${p.real_name}</label>
          <input type="text" name="n${p.id}" maxlength="40" value="${p.nickname}">
          ${p.nickname ? html`<button type="button" class="btn btn-sm btn-danger" data-clear="${p.id}">Remove nickname</button>` : html`<span></span>`}</div>`)}`,
      onSubmit: async (v) => {
        for (const p of list) {
          if (v[`n${p.id}`] !== p.nickname) await save(p.id, v[`n${p.id}`]);
        }
        await changed();
      },
    });
    modal.el.addEventListener('click', async (e) => {
      const b = e.target.closest('[data-clear]');
      if (!b) return;
      const person = list.find((p) => String(p.id) === b.dataset.clear);
      try {
        await save(person.id, '');
        person.nickname = '';
        $(`[name=n${person.id}]`, modal.el).value = '';
        b.remove();
        toast('Nickname removed.', 'ok');
        await changed();
      } catch (err) { fail(err); }
    });
  }

  async function act(id, action) {
    const c = people.find((p) => p.id === id);
    if (action === 'nicknames') return nicknames(id);
    if (action === 'search') return searchHistory(id);
    if (action === 'pins') return pinnedList(id);
    if (action === 'photos') return photoList(id);
    if (action === 'profile') { location.hash = `#/user?id=${id}`; return null; }
    if (action === 'new-group-with' || action === 'add-people-new') return newGroup([id]);  // adding to a private chat starts a group
    if (action === 'add-people') return addPeople(id);
    if (action === 'group-name') return renameGroup(c);
    if (action === 'group-photo-remove') return saveGroup(id, { photo: '' });
    if (action === 'leave') return leaveGroup(id);

    await post('/api/chat/state', { with: id, action });
    window.dispatchEvent(new Event('epfr:notices'));
    // marking the open conversation unread would be undone by the next check, so close it
    if (action === 'unread' && id === peer) return open(null);
    return changed();
  }

  // ---------------------------------------------------------------- events
  $('#c-new', container).addEventListener('click', () => newGroup());

  $('#c-people', container).addEventListener('click', async (e) => {
    if (e.target.closest('a, .menu-file')) return;  // profile link and file chooser handle themselves
    const row = e.target.closest('[data-peer]');
    if (!row) return;
    const id = Number(row.dataset.peer);
    if (e.target.closest('[data-menu]')) { openMenu = openMenu === id ? null : id; drawPeople(); return; }
    const button = e.target.closest('[data-act]');
    try {
      if (button) {
        openMenu = null;
        drawPeople();
        await act(id, button.dataset.act);
        return;
      }
      await open(id);
    } catch (err) { fail(err); }
  });

  // group chats only: the picture opens large, the name opens "Change group name"
  const groupClicks = (e) => {
    const c = current();
    if (!c || c.id > 0) return;
    if (e.target.closest('[data-group-view]')) openImageViewer(c.photo, c.name);
    else if (e.target.closest('[data-group-rename]')) renameGroup(c);
  };
  $('#c-title', container).addEventListener('click', groupClicks);
  side.addEventListener('click', groupClicks);

  side.addEventListener('click', (e) => {
    const option = e.target.closest('[data-act]');
    const out = e.target.closest('[data-remove-member]');
    const pin = e.target.closest('[data-jump]');
    if (pin) jump(Number(pin.dataset.jump)).catch(fail);
    if (option) Promise.resolve(act(peer, option.dataset.act)).catch(fail);
    if (out) removeMember(Number(out.dataset.removeMember), out.dataset.name);
  });

  // like the profile picture, a group photo is only uploaded after a yes
  $('.chat', container).addEventListener('change', (e) => {
    if (!e.target.dataset.groupPhoto) return;
    const id = Number(e.target.dataset.groupPhoto);
    const file = e.target.files[0];
    openMenu = null;
    drawPeople();
    if (!file) return;
    if (file.size > MAX_BYTES) { toast('That picture is larger than 2 MB.', 'bad'); return; }
    const reader = new FileReader();
    reader.onload = () => openModal({
      title: 'Set group photo?',
      size: 'narrow',
      body: html`<div class="picture-preview"><img src="${reader.result}" alt="Preview"></div><p class="center">Do you want to set this as the group photo?</p>`,
      buttons: [
        { label: 'No', onClick: (close) => close() },
        { label: 'Yes, set photo', kind: 'btn-primary', onClick: async (close) => { close(); await saveGroup(id, { photo: String(reader.result).split(',')[1] }); } },
      ],
    });
    reader.readAsDataURL(file);
  });

  const messageById = (id) => messages.find((x) => x.id === Number(id));
  log.addEventListener('click', async (e) => {
    const seen = e.target.closest('[data-seen]');
    if (seen) { seenDetails(Number(seen.dataset.seen)); return; }
    const quote = e.target.closest('[data-jump]');
    if (quote) { jump(Number(quote.dataset.jump)).catch(fail); return; }
    const dots = e.target.closest('[data-msg-menu]');
    if (dots) { showMessageMenu(Number(dots.dataset.msgMenu)); return; }
    const choice = e.target.closest('[data-msg-act]');
    if (choice) {
      const m = messageById(choice.closest('[data-message]').dataset.message);
      try { await messageAction(m, choice.dataset.msgAct); } catch (err) { fail(err); }
      return;
    }
    if (msgMenu !== null) showMessageMenu(msgMenu);  // click elsewhere closes it
  });
  // right click opens the same menu as the three dots (pictures included)
  log.addEventListener('contextmenu', (e) => {
    const item = e.target.closest('[data-message]');
    if (!item) return;
    e.preventDefault();
    msgMenu = null;
    showMessageMenu(Number(item.dataset.message));
  });
  $('#c-reply button', container).addEventListener('click', () => setReply(null));
  $('#c-pinbar', container).addEventListener('click', () => pinnedList(peer).catch(fail));
  const fileBox = $('#c-file', container);
  const chosen = () => [...form.elements.picture.files];
  const drawFile = () => {
    const files = chosen();
    fileBox.classList.toggle('hidden', !files.length);
    $('span', fileBox).textContent = files.length > 1 ? `${files.length} pictures` : files.length ? files[0].name : '';
  };
  const clearFile = () => { form.elements.picture.value = ''; drawFile(); };
  form.elements.picture.addEventListener('change', () => {
    if (chosen().length > MAX_IMAGES) { toast('Send up to 3 pictures at a time.', 'bad'); clearFile(); return; }
    if (chosen().some((f) => f.size > MAX_BYTES)) { toast('Each picture must be 2 MB or smaller.', 'bad'); clearFile(); return; }
    drawFile();
  });
  $('button', fileBox).addEventListener('click', clearFile);

  form.elements.body.addEventListener('input', (e) => suggestMentions(e.target));
  form.elements.body.addEventListener('keydown', (e) => {
    if (!mentionChoices.length) return;
    if (e.key === 'ArrowDown' || e.key === 'ArrowUp') {
      e.preventDefault();
      mentionIndex = (mentionIndex + (e.key === 'ArrowDown' ? 1 : mentionChoices.length - 1)) % mentionChoices.length;
      drawMentions();
    } else if (e.key === 'Enter' || e.key === 'Tab') { e.preventDefault(); pickMention(mentionIndex); }
    else if (e.key === 'Escape') closeMentions();
  });
  form.elements.body.addEventListener('blur', () => setTimeout(closeMentions, 150));
  mentionBox().addEventListener('mousedown', (e) => {
    const b = e.target.closest('[data-mention]');
    if (b) { e.preventDefault(); pickMention(Number(b.dataset.mention)); }
  });

  form.addEventListener('submit', async (e) => {
    e.preventDefault();
    const input = form.elements.body;
    const text = input.value.trim();
    const files = chosen();
    if (peer === null || (!text && !files.length)) return;
    const button = $('button[type=submit]', form);
    if (button.disabled) return;
    const recipient = peer;
    const reply = replyTo;
    const original = input.value;
    button.disabled = true;
    try {
      const images = await Promise.all(files.map(readBase64));
      if (recipient !== peer || !alive()) return;
      await post('/api/chat/messages', { to: recipient, body: text, images, reply_to: reply?.id || 0 });
      if (!alive()) return;
      if (recipient !== peer) {
        const draft = drafts.get(recipient);
        if (draft) {
          if (draft.text === original) draft.text = '';
          if (draft.reply === reply) draft.reply = null;
          if (draft.files.every((file, i) => file === files[i])) draft.files = [];
        }
        return;
      }
      if (replyTo === reply) setReply(null);
      cursor = {};
      if (input.value === original) input.value = '';
      if (chosen().every((file, i) => file === files[i])) clearFile();
      await refresh(false);
      log.scrollTop = log.scrollHeight;
    } catch (err) { fail(err); }
    finally { button.disabled = false; }
  });

  await refresh(false);  // the list first, then the conversation with the newest message
  await open(people.length ? people[0].id : null);
  const listeners = new AbortController();
  const resume = () => refresh(true);
  window.addEventListener('online', resume, { signal: listeners.signal });
  document.addEventListener('visibilitychange', resume, { signal: listeners.signal });
  const timer = setInterval(() => {
    if (!alive()) { listeners.abort(); clearInterval(timer); return; }
    resume();
  }, POLL_MS);
}
