import test from 'node:test';
import assert from 'node:assert/strict';
import { friendly } from '../web/js/notice.js';

test('legacy PIN notices no longer promise access to a password', () => {
  const original = { kind: 'security', title: 'You need it to see your password.' };
  assert.equal(friendly(original).text, 'Set a 4-digit PIN to confirm sensitive actions.');
  assert.equal(original.title, 'You need it to see your password.');
});

test('other security notification text is preserved', () => {
  const title = 'Set a PIN to confirm changes.';
  assert.equal(friendly({ kind: 'security', title }).text, title);
});
