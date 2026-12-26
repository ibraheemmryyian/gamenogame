// Which server we talk to, and which saved identity it may see. A link must never be able to
// redirect a player's token: ?ws= works only in development builds and only for this machine.
const LOCAL = new Set(['localhost', '127.0.0.1', '[::1]']);
export function pickEndpoint({ protocol, host }, override, dev) {
  const same = `${protocol === 'https:' ? 'wss' : 'ws'}://${host}/ws`;
  if (!dev || !override) return same;
  let u; try { u = new URL(override); } catch { console.warn('[net] ignoring malformed ?ws='); return same; }
  if ((u.protocol === 'ws:' || u.protocol === 'wss:') && LOCAL.has(u.hostname)) return u.href;
  console.warn('[net] ignoring non-local ?ws='); return same;
}
/** tokens are stored per server host so one server's token is never sent to another */
export const tokenKeyFor = (url, name) => `hush.token.${new URL(url).host}${name ? '.' + name : ''}`;
