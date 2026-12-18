// Thin wrapper around fetch for the C++ backend.

export class ApiError extends Error {
  constructor(status, message) {
    super(message);
    this.status = status;
  }
}

let onUnauthorized = () => {};
export const setUnauthorizedHandler = (fn) => { onUnauthorized = fn; };

export function qs(params) {
  const p = new URLSearchParams();
  Object.entries(params || {}).forEach(([k, v]) => {
    if (v !== undefined && v !== null && v !== '') p.set(k, v);
  });
  const s = p.toString();
  return s ? `?${s}` : '';
}

export async function api(method, url, body, signal) {
  let res, text;
  try {
    res = await fetch(url, {
      method, signal,
      credentials: 'same-origin',
      headers: { 'Content-Type': 'application/json', 'X-EPFR': '1' },
      body: body === undefined ? undefined : JSON.stringify(body),
    });
    text = await res.text();
  } catch (e) {
    throw new ApiError(0, 'Cannot reach the application. Make sure the program window is still open.');
  }

  let data = null;
  if (text) {
    try { data = JSON.parse(text); } catch (e) { /* not json */ }
  }
  if (!res.ok) {
    if (res.status === 401 && !url.endsWith('/api/login')) onUnauthorized();
    throw new ApiError(res.status, (data && data.error) || `Request failed (${res.status})`);
  }
  return data;
}

// A stalled poll must not block the next reconnect. Never retry writes automatically.
export const poll = (url, params) => api('GET', url + qs(params), undefined, AbortSignal.timeout(15000));
export const get = (url, params) => api('GET', url + qs(params));
export const post = (url, body) => api('POST', url, body || {});
export const put = (url, body) => api('PUT', url, body || {});
export const del = (url, body) => api('DELETE', url, body);
