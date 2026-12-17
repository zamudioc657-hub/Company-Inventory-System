// Per-computer display preferences (not user data, so they stay in the browser).
const apply = () => {
  document.documentElement.dataset.theme = theme();
  const layout = document.getElementById('layout');
  if (layout) layout.classList.toggle('collapsed', sidebarCollapsed());
};

export const theme = () => (localStorage.getItem('epfr.theme') === 'dark' ? 'dark' : 'light');
export const sidebarCollapsed = () => localStorage.getItem('epfr.sidebar') !== 'open';  // the icon rail is the default look

export function setTheme(value) {
  localStorage.setItem('epfr.theme', value);
  apply();
  window.dispatchEvent(new Event('epfr:theme'));
}
export const toggleTheme = () => setTheme(theme() === 'dark' ? 'light' : 'dark');

export function setSidebarCollapsed(collapsed) {
  localStorage.setItem('epfr.sidebar', collapsed ? 'collapsed' : 'open');
  apply();
}
export const toggleSidebar = () => setSidebarCollapsed(!sidebarCollapsed());

apply();
