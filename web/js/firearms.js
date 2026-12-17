// Which ammunition suits which firearm. Calibers are read from the text the range already has (product name,
// equipment name or the caliber field), so no new data is needed to start. Unknown means "do not block".
const GROUPS = {
  '9mm': ['9mm', '9x19', '9 mm'], '.45 ACP': ['.45', '45 acp', '45acp'], '.40 S&W': ['.40', '40 s&w'], '.380 ACP': ['.380', '380 acp'], '.22 LR': ['.22', '22 lr', '22lr'],
  '.38/.357': ['.38', '.357', '357 mag', '38 special'], '10mm': ['10mm'], '5.56/.223': ['5.56', '.223', '223 rem'],
  '7.62x39': ['7.62x39'], '.308/7.62x51': ['.308', '7.62x51', '7.62 nato', '308 win'], '.30-06': ['.30-06', '30-06'], '.338': ['.338'],
  '12 gauge': ['12 gauge', '12ga', '12-gauge', '12 ga'], '20 gauge': ['20 gauge', '20ga', '20-gauge', '20 ga'],
};
// what each kind of firearm can normally shoot, used when its caliber is not written down
const BY_TYPE = {
  pistol: ['9mm', '.45 ACP', '.40 S&W', '.380 ACP', '.22 LR', '.38/.357', '10mm'],
  rifle: ['5.56/.223', '7.62x39', '.308/7.62x51', '.30-06', '.22 LR'],
  shotgun: ['12 gauge', '20 gauge'],
  sniper: ['.308/7.62x51', '.338', '.30-06', '5.56/.223'],
};
// longer words first, so ".223" is not read as ".22"
const WORDS = Object.entries(GROUPS).flatMap(([group, words]) => words.map((w) => [w, group])).sort((a, b) => b[0].length - a[0].length);

export function caliberOf(text) {
  const t = String(text || '').toLowerCase();
  const hit = WORDS.find(([w]) => t.includes(w));
  return hit ? hit[1] : '';
}

// by the category type, or by a category named after ammunition (not every range sets the type)
export const isAmmo = (product) => product.inventory_type === 'ammunition' || /ammunition|ammo/i.test(product.category || '');
export const ammoCaliber = (product) => caliberOf(`${product.name} ${product.description || ''}`);
// gun: { type, caliber, name }
export const gunCaliber = (gun) => caliberOf(gun.caliber || gun.name);

// true when this ammunition can be fired from this firearm (or when we cannot tell)
export function fits(gun, product) {
  const ammo = ammoCaliber(product);
  if (!ammo) return true;
  const own = gunCaliber(gun);
  if (own) return own === ammo;
  return (BY_TYPE[gun.type] || []).includes(ammo);
}
