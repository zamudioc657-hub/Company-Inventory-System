import { state as fmt } from './util.js';

// Shared application state. Filled in after login.
export const app = {
  me: null,        // { user, permissions, app, company }
  logo: 'assets/logo-placeholder.svg',

  can(permission) {
    return !!this.me && this.me.permissions.includes(permission);
  },
  canAny(...permissions) {
    return permissions.some((p) => this.can(p));
  },
  get user() { return this.me ? this.me.user : null; },
  get company() { return this.me ? this.me.company : {}; },
  get info() { return this.me ? this.me.app : {}; },

  setMe(me) {
    this.me = me;
    if (me && me.company && me.company.company_logo) this.logo = me.company.company_logo;
    fmt.currency = (me && me.company && me.company.currency_symbol) || '$';
  },
};

// Looks for the company logo the user dropped into web/assets/. Falls back to the placeholder.
export function detectLogo() {
  const names = ['logo.png', 'logo.jpg', 'logo.jpeg', 'logo.svg', 'logo.webp'];
  return new Promise((resolve) => {
    let i = 0;
    const next = () => {
      if (i >= names.length) return resolve('assets/logo-placeholder.svg');
      const img = new Image();
      const src = `assets/${names[i++]}`;
      img.onload = () => resolve(src);
      img.onerror = next;
      img.src = `${src}?v=${Date.now()}`;
    };
    next();
  });
}
