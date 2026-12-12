'use strict';
/* SOCIALY single-page app. Talks only to the C++ REST API (/api/*). */
const $ = (s, r = document) => r.querySelector(s);
const $$ = (s, r = document) => Array.from(r.querySelectorAll(s));
const esc = s => String(s == null ? '' : s).replace(/[&<>"']/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]));

const ICONS = {
  home: '<path d="M3 11l9-8 9 8"/><path d="M5 10v10h5v-6h4v6h5V10"/>',
  compass: '<circle cx="12" cy="12" r="9"/><path d="M15.5 8.5l-2 5-5 2 2-5z"/>',
  users: '<circle cx="9" cy="8" r="3.5"/><path d="M2.5 20c0-3.6 2.9-6 6.5-6s6.5 2.4 6.5 6"/><path d="M16 4.6a3.5 3.5 0 010 6.8M18 14.3c2.2.6 3.5 2.5 3.5 5.7"/>',
  bell: '<path d="M6 16v-5a6 6 0 0112 0v5l2 2H4z"/><path d="M10 21h4"/>',
  user: '<circle cx="12" cy="8" r="4"/><path d="M4 21c0-4 3.6-6.5 8-6.5s8 2.5 8 6.5"/>',
  heart: '<path d="M12 20.5s-8.5-5-8.5-11A4.7 4.7 0 0112 6.6a4.7 4.7 0 018.5 2.9c0 6-8.5 11-8.5 11z"/>',
  comment: '<path d="M4 5h16v11H9l-5 4z"/>',
  trash: '<path d="M4 7h16M9 7V4h6v3M6 7l1 13h10l1-13"/>',
  edit: '<path d="M4 20h4L19 9l-4-4L4 16z"/>',
  undo: '<path d="M9 14L4 9l5-5"/><path d="M4 9h10a6 6 0 010 12h-3"/>',
  search: '<circle cx="11" cy="11" r="7"/><path d="M20 20l-4-4"/>',
  logout: '<path d="M9 4H5v16h4"/><path d="M16 8l4 4-4 4M20 12H9"/>',
  image: '<rect x="3" y="4" width="18" height="16" rx="3"/><circle cx="9" cy="10" r="2"/><path d="M21 16l-5-5-9 9"/>',
  x: '<path d="M6 6l12 12M18 6L6 18"/>',
  check: '<path d="M5 12l5 5 9-10"/>',
  flame: '<path d="M12 3c1 4 5 5.5 5 10a5 5 0 01-10 0c0-2 1-3 2-4 0 2 1 3 2 3 0-3-1-5 1-9z"/>'
};
const icon = n => `<svg class="i" viewBox="0 0 24 24" aria-hidden="true">${ICONS[n] || ''}</svg>`;
const LOGO = `<svg viewBox="0 0 34 34" aria-hidden="true"><defs><linearGradient id="lg" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#8067F7"/><stop offset="1" stop-color="#36A3F7"/></linearGradient></defs><rect width="34" height="34" rx="10" fill="url(#lg)"/><path d="M10 22L24 12M10 22l11 5M24 12l-3 15" stroke="#fff" stroke-width="1.7" fill="none" stroke-linecap="round"/><circle cx="10" cy="22" r="3.4" fill="#fff"/><circle cx="24" cy="12" r="3.4" fill="#fff"/><circle cx="21" cy="27" r="2.5" fill="#101426"/></svg>`;

let me = null;
let currentRoute = '';

/* ------------------------------------------------------------ api */
async function api(method, path, form) {
  const opt = { method, credentials: 'same-origin' };
  if (form) opt.body = new URLSearchParams(form);
  const r = await fetch(path, opt);
  let j = null;
  try { j = await r.json(); } catch (e) { /* empty body */ }
  if (!r.ok) {
    const err = new Error((j && j.error) || 'Something went wrong');
    err.status = r.status;
    throw err;
  }
  return j;
}
async function upload(path, file) {
  const r = await fetch(path, { method: 'POST', credentials: 'same-origin', body: file, headers: { 'Content-Type': file.type || 'application/octet-stream' } });
  let j = null;
  try { j = await r.json(); } catch (e) { /* ignore */ }
  if (!r.ok) throw new Error((j && j.error) || 'Upload failed');
  return j;
}
const qs = o => new URLSearchParams(o).toString();

/* ------------------------------------------------------------ helpers */
function toast(msg, kind) {
  const t = document.createElement('div');
  t.className = 'toast ' + (kind || '');
  t.textContent = msg;
  $('#toasts').appendChild(t);
  setTimeout(() => t.remove(), 3200);
}
function ago(t) {
  const d = Math.floor(Date.now() / 1000) - t;
  if (d < 45) return 'just now';
  if (d < 3600) return Math.max(1, Math.floor(d / 60)) + 'm ago';
  if (d < 86400) return Math.floor(d / 3600) + 'h ago';
  if (d < 604800) return Math.floor(d / 86400) + 'd ago';
  return new Date(t * 1000).toLocaleDateString();
}
function hue(name) { let h = 0; for (const c of name) h = (h * 31 + c.charCodeAt(0)) % 80; return 225 + h; }
function av(u, size) {
  size = size || 40;
  const dim = `width:${size}px;height:${size}px`;
  if (u.avatar) return `<img class="av" style="${dim}" src="${esc(u.avatar)}" alt="">`;
  const h = hue(u.username || 'x');
  const letter = Array.from(u.displayName || u.username || '?')[0].toUpperCase();
  return `<div class="av" style="${dim};font-size:${Math.round(size * 0.42)}px;background:linear-gradient(135deg,hsl(${h} 70% 58%),hsl(${h + 45} 78% 50%))">${esc(letter)}</div>`;
}
const profileLink = u => `#/u/${esc(u.username)}`;
const snippet = (s, n) => { s = s || ''; return s.length > n ? s.slice(0, n) + '…' : s; };

function modal(html) {
  const o = document.createElement('div');
  o.className = 'overlay';
  o.innerHTML = `<div class="dialog" role="dialog" aria-modal="true">${html}</div>`;
  o.addEventListener('mousedown', e => { if (e.target === o) o.remove(); });
  $('#modal-root').appendChild(o);
  const f = $('input,textarea', o); if (f) f.focus();
  return o;
}
function confirmDialog(text, okLabel) {
  return new Promise(res => {
    const o = modal(`<h3>${esc(text)}</h3><div class="acts"><button class="btn" data-x="no">Cancel</button><button class="btn danger" data-x="yes">${esc(okLabel || 'Delete')}</button></div>`);
    o.addEventListener('click', e => { const b = e.target.closest('[data-x]'); if (!b) return; o.remove(); res(b.dataset.x === 'yes'); });
  });
}

/* ------------------------------------------------------------ components */
function relBtn(u) {
  const n = esc(u.username), r = u.relation;
  if (r === 'self' || (me && u.id === me.id)) return '';
  if (r === 'friends') return `<button class="btn sm" data-act="unfriend" data-u="${n}" title="Remove friend">${icon('check')} Friends</button>`;
  if (r === 'request_sent') return `<button class="btn sm" data-act="fr-cancel" data-u="${n}" title="Cancel request">Requested</button>`;
  if (r === 'request_received') return `<button class="btn sm primary" data-act="fr-accept" data-u="${n}">Accept</button><button class="btn sm" data-act="fr-reject" data-u="${n}">Decline</button>`;
  return `<button class="btn sm primary" data-act="fr-send" data-u="${n}">Add friend</button>`;
}
function personRow(u, extra) {
  return `<div class="person">${av(u, 44)}<div class="nm"><a href="${profileLink(u)}"><b class="ellip">${esc(u.displayName)}</b></a><small class="ellip">@${esc(u.username)}${extra ? ' ' + extra : ''}</small></div>${relBtn(u)}</div>`;
}
function miniPost(p) {
  return `<a class="person" href="#/post/${p.id}">${av(p.author, 38)}<div class="nm"><b class="ellip">${esc(p.author.displayName)}</b><small class="ellip" dir="auto">${esc(snippet(p.content, 70) || 'Photo')}</small></div><span class="muted row" style="gap:4px">${icon('heart')}${p.likes}</span></a>`;
}
function postCard(p) {
  const mine = me && p.author.id === me.id;
  const edited = p.updatedAt > p.createdAt ? '<span class="edited">edited</span>' : '';
  return `<article class="card post" data-post="${p.id}">
    <header>
      <a href="${profileLink(p.author)}">${av(p.author, 44)}</a>
      <div class="grow"><a class="name ellip" href="${profileLink(p.author)}">${esc(p.author.displayName)}</a>
        <div class="muted ellip" style="font-size:13px">@${esc(p.author.username)} &nbsp;${esc(ago(p.createdAt))} ${edited}</div></div>
      ${mine ? `<button class="ghost" data-act="post-edit" data-id="${p.id}" title="Edit post" aria-label="Edit post">${icon('edit')}</button><button class="ghost" data-act="post-del" data-id="${p.id}" title="Delete post" aria-label="Delete post">${icon('trash')}</button>` : ''}
    </header>
    <div class="body" dir="auto">${esc(p.content)}</div>
    ${p.image ? `<a href="${esc(p.image)}" target="_blank" rel="noopener"><img class="pic" loading="lazy" src="${esc(p.image)}" alt="Post image"></a>` : ''}
    <footer>
      <button class="ghost like ${p.liked ? 'on' : ''}" data-act="like" data-id="${p.id}" aria-label="Like">${icon('heart')}<span>${p.likes}</span></button>
      <button class="ghost" data-act="comments" data-id="${p.id}" aria-label="Comments">${icon('comment')}<span class="ccount">${p.comments}</span></button>
    </footer>
    <div class="comments" hidden></div>
  </article>`;
}
function commentsHtml(list, postId) {
  return list.map(c => `<div class="comment" data-cid="${c.id}">${av(c.author, 32)}<div class="bub"><a href="${profileLink(c.author)}"><b>${esc(c.author.displayName)}</b></a> <small class="muted">${esc(ago(c.createdAt))}</small><p dir="auto">${esc(c.text)}</p></div>${me && c.author.id === me.id ? `<button class="ghost x" data-act="comment-del" data-id="${postId}" data-cid="${c.id}" aria-label="Delete comment">${icon('trash')}</button>` : ''}</div>`).join('') +
    `<form class="cform" data-form="comment" data-id="${postId}"><input class="inp" name="text" dir="auto" maxlength="500" placeholder="Write a comment…" autocomplete="off"><button class="btn primary sm">Send</button></form>`;
}
function setPostStats(p) {
  $$(`[data-post="${p.id}"]`).forEach(a => {
    const lb = $('.like', a);
    lb.classList.toggle('on', p.liked);
    $('span', lb).textContent = p.likes;
    $('.ccount', a).textContent = p.comments;
  });
}
function searchBox() {
  return `<div class="search">${icon('search')}<input class="inp" type="search" placeholder="Search people by username" aria-label="Search people" autocomplete="off"><div class="results" hidden></div></div>`;
}
function empty(title, text) { return `<div class="card empty"><b>${esc(title)}</b>${esc(text)}</div>`; }

/* ------------------------------------------------------------ shell + auth */
function setMe(j) { me = Object.assign({}, j.user, { bio: j.bio, unread: j.unread, friends: j.friends, posts: j.posts }); }

function renderAuth(mode) {
  mode = mode || 'login';
  const signup = mode === 'signup';
  $('#app').innerHTML = `<div class="auth">
    <section class="hero">
      <div class="brand" style="padding:0">${LOGO}<span>SOCIALY</span></div>
      <div><h1>Every connection is a few steps away.</h1><p>Share moments, find friends of friends and see how close you really are to everyone on the network.</p></div>
      <svg class="net" viewBox="0 0 520 260" aria-hidden="true"><g><line x1="60" y1="190" x2="170" y2="90"/><line x1="170" y1="90" x2="300" y2="150"/><line x1="170" y1="90" x2="290" y2="40"/><line x1="300" y1="150" x2="430" y2="80"/><line x1="290" y1="40" x2="430" y2="80"/><line x1="300" y1="150" x2="380" y2="225"/><line x1="430" y1="80" x2="490" y2="170"/></g>
        <circle cx="60" cy="190" r="9"/><circle class="b" cx="170" cy="90" r="12"/><circle cx="300" cy="150" r="9"/><circle class="b" cx="290" cy="40" r="7"/><circle cx="430" cy="80" r="11"/><circle class="b" cx="380" cy="225" r="8"/><circle cx="490" cy="170" r="7"/></svg>
    </section>
    <section class="formside"><div class="formbox">
      <h2>${signup ? 'Create your account' : 'Welcome back'}</h2>
      <p class="muted" style="margin:0">${signup ? 'It takes less than a minute.' : 'Log in to see what your friends are up to.'}</p>
      <div class="seg"><button data-auth="login" class="${signup ? '' : 'on'}">Log in</button><button data-auth="signup" class="${signup ? 'on' : ''}">Sign up</button></div>
      <form data-form="${signup ? 'register' : 'login'}">
        ${signup ? '<label class="field"><span>Display name</span><input class="inp" name="displayName" maxlength="40" autocomplete="name" required></label>' : ''}
        <label class="field"><span>Username</span><input class="inp" name="username" maxlength="20" autocomplete="username" ${signup ? 'placeholder="letters, numbers and _"' : ''} required></label>
        <label class="field"><span>Password</span><input class="inp" type="password" name="password" minlength="${signup ? 6 : 1}" maxlength="100" autocomplete="${signup ? 'new-password' : 'current-password'}" required></label>
        <p class="err" id="auth-err" role="alert"></p>
        <button class="btn primary" style="width:100%;padding:12px">${signup ? 'Create account' : 'Log in'}</button>
      </form></div></section></div>`;
}

function renderShell() {
  const nav = (href, ic, label, extra) => `<a href="${href}" data-nav="${href}">${icon(ic)}<span>${label}</span>${extra || ''}</a>`;
  const badge = `<span class="badge" data-badge hidden></span>`;
  $('#app').innerHTML = `<div class="shell">
    <aside class="side">
      <a class="brand" href="#/">${LOGO}<span>SOCIALY</span></a>
      <nav class="nav">
        ${nav('#/', 'home', 'Home')}${nav('#/explore', 'compass', 'Explore')}${nav('#/friends', 'users', 'Friends')}${nav('#/notifications', 'bell', 'Notifications', badge)}${nav('#/u/' + esc(me.username), 'user', 'Profile')}
        <button data-act="undo" title="Undo your last friend or like action">${icon('undo')}<span>Undo last action</span></button>
      </nav>
      <div class="spacer"></div>
      <div class="mecard">${av(me, 40)}<div class="who"><b>${esc(me.displayName)}</b><small>@${esc(me.username)}</small></div><button class="ghost" data-act="logout" title="Log out" aria-label="Log out">${icon('logout')}</button></div>
    </aside>
    <main class="main"><div class="topbar">${searchBox()}</div><div id="view"></div></main>
    <aside class="rail">${searchBox()}<div id="rail-body"></div></aside>
  </div>
  <nav class="tabbar">
    <a href="#/" data-nav="#/" aria-label="Home">${icon('home')}</a><a href="#/explore" data-nav="#/explore" aria-label="Explore">${icon('compass')}</a>
    <a href="#/friends" data-nav="#/friends" aria-label="Friends">${icon('users')}</a>
    <a href="#/notifications" data-nav="#/notifications" aria-label="Notifications">${icon('bell')}<span class="badge" data-badge hidden></span></a>
    <a href="#/u/${esc(me.username)}" data-nav="#/u/${esc(me.username)}" aria-label="Profile">${icon('user')}</a></nav>`;
  setBadge(me.unread || 0);
  refreshRail();
}
function setBadge(n) {
  me.unread = n;
  $$('[data-badge]').forEach(b => { b.textContent = n > 99 ? '99+' : n; b.hidden = !n; });
}
async function refreshRail() {
  const body = $('#rail-body');
  if (!body) return;
  try {
    const [tr, sg] = await Promise.all([api('GET', '/api/trending?limit=3'), api('GET', '/api/suggestions?limit=4')]);
    body.innerHTML = `<div class="card"><h3>${icon('flame')} Trending<span class="tag">Max Heap</span></h3>${tr.posts.length ? tr.posts.map(miniPost).join('') : '<p class="muted" style="margin:0">Nothing trending yet.</p>'}</div>
      <div class="card"><h3>You may know<span class="tag">Graph + Heap</span></h3>${sg.users.length ? sg.users.map(u => personRow(u, `<span>${u.score} mutual</span>`)).join('') : '<p class="muted" style="margin:0">Add a few friends and suggestions will appear here.</p>'}</div>`;
  } catch (e) { /* rail is optional */ }
}

/* ------------------------------------------------------------ router */
async function route() {
  if (!me) { renderAuth('login'); return; }
  if (!$('#view')) renderShell();
  const h = location.hash || '#/';
  currentRoute = h;
  $$('[data-nav]').forEach(a => a.classList.toggle('on', a.dataset.nav === h));
  const v = $('#view');
  let m;
  try {
    if (h === '#/' || h === '') await pageHome(v);
    else if (h === '#/explore') await pageExplore(v);
    else if (h === '#/friends') await pageFriends(v);
    else if (h === '#/notifications') await pageNotifications(v);
    else if ((m = h.match(/^#\/u\/([A-Za-z0-9_]+)(?:\/(friends))?$/))) await pageProfile(v, m[1], m[2] || 'posts');
    else if ((m = h.match(/^#\/post\/(\d+)$/))) await pagePost(v, m[1]);
    else v.innerHTML = empty('Page not found', 'That page does not exist.');
  } catch (e) {
    if (e.status === 401) { me = null; renderAuth('login'); return; }
    v.innerHTML = empty('Something went wrong', e.message);
  }
}

/* ------------------------------------------------------------ pages */
let feedOffset = 0;
async function pageHome(v) {
  v.innerHTML = `<h1 class="page-title">Home</h1>${composerHtml()}<div id="feed"></div><div id="more" style="text-align:center;margin-top:14px"></div>`;
  feedOffset = 0;
  await loadFeed(true);
}
function composerHtml() {
  const first = esc((me.displayName || me.username).split(' ')[0]);
  return `<div class="card composer"><div class="row" style="align-items:flex-start">${av(me, 44)}<div class="grow">
    <textarea dir="auto" id="c-text" maxlength="2000" placeholder="What's on your mind, ${first}?" aria-label="New post"></textarea>
    <div class="preview" id="c-prev" hidden><img alt="Preview"><button data-act="c-rm" title="Remove photo" aria-label="Remove photo">${icon('x')}</button></div></div></div>
    <div class="bar"><label class="ghost" style="cursor:pointer">${icon('image')}<span>Photo</span><input type="file" id="c-file" accept="image/png,image/jpeg,image/gif,image/webp" hidden></label>
    <span class="count" id="c-count">0 / 2000</span><button class="btn primary" id="c-post" data-act="c-post" disabled>Post</button></div></div>`;
}
async function loadFeed(first) {
  const j = await api('GET', '/api/feed?' + qs({ offset: feedOffset, limit: 20 }));
  const feed = $('#feed');
  if (!feed) return;
  if (first && !j.posts.length) feed.innerHTML = empty('Your feed is quiet', 'Post something, or add friends to see what they share. Find people in Explore.');
  else feed.insertAdjacentHTML('beforeend', j.posts.map(p => `<div style="margin-top:14px">${postCard(p)}</div>`).join(''));
  feedOffset += j.posts.length;
  $('#more').innerHTML = j.posts.length === 20 ? '<button class="btn" data-act="more">Load more</button>' : '';
}

async function pageProfile(v, name, tab) {
  const p = await api('GET', '/api/users/' + name);
  const u = p.user, own = u.id === me.id;
  const rel = Object.assign({}, u, { relation: p.relation });
  v.innerHTML = `<div class="card pcard"><div class="cover"></div><div class="pbody">
    <div class="phead">${av(u, 96)}<div class="grow" style="padding-top:8px"><h1 style="margin:0;font-size:24px">${esc(u.displayName)}</h1><div class="muted">@${esc(u.username)}</div></div>
      <div class="acts">${own ? `<button class="btn sm" data-act="edit-profile">${icon('edit')} Edit profile</button><label class="btn sm" style="cursor:pointer">${icon('image')} Photo<input type="file" id="av-file" accept="image/png,image/jpeg,image/gif,image/webp" hidden></label><button class="btn sm mob" data-act="undo">${icon('undo')} Undo</button><button class="btn sm mob" data-act="logout">${icon('logout')} Log out</button>` : relBtn(rel)}</div></div>
    ${p.bio ? `<p dir="auto" style="margin:14px 0 0;white-space:pre-wrap;overflow-wrap:anywhere">${esc(p.bio)}</p>` : own ? '<p class="muted" style="margin:14px 0 0">Add a short bio so people know who you are.</p>' : ''}
    <div class="pstats"><div><b>${p.posts}</b><span>Posts</span></div><div><b>${p.friends}</b><span>Friends</span></div>${own ? '' : `<div><b>${p.mutual}</b><span>Mutual</span></div>`}<div><b>${new Date(p.createdAt * 1000).toLocaleDateString(undefined, { month: 'short', year: 'numeric' })}</b><span>Joined</span></div></div></div></div>
    <div class="tabs"><button class="${tab === 'posts' ? 'on' : ''}" data-go="#/u/${esc(u.username)}">Posts</button><button class="${tab === 'friends' ? 'on' : ''}" data-go="#/u/${esc(u.username)}/friends">Friends</button></div><div id="ptab"></div>`;
  if (tab === 'friends') {
    const f = await api('GET', `/api/users/${name}/friends`);
    $('#ptab').innerHTML = f.users.length ? `<div class="card">${f.users.map(x => personRow(x)).join('')}</div>` : empty('No friends yet', own ? 'Find people in Explore and send a few requests.' : `${u.displayName} has no friends yet.`);
  } else {
    const j = await api('GET', `/api/users/${name}/posts?limit=50`);
    $('#ptab').innerHTML = j.posts.length ? j.posts.map(p2 => `<div style="margin-bottom:14px">${postCard(p2)}</div>`).join('') : empty('No posts yet', own ? 'Share your first post from Home.' : `${u.displayName} has not posted yet.`);
  }
}

async function pagePost(v, id) {
  const p = await api('GET', '/api/posts/' + id);
  v.innerHTML = `<h1 class="page-title">Post</h1>${postCard(p)}`;
  await toggleComments($('[data-post]', v), true);
}

async function pageFriends(v) {
  const [fr, rq, sg] = await Promise.all([api('GET', '/api/friends'), api('GET', '/api/friends/requests'), api('GET', '/api/suggestions?limit=8')]);
  v.innerHTML = `<h1 class="page-title">Friends</h1>
    ${rq.incoming.length ? `<div class="card"><h3>Friend requests <span class="badge">${rq.incoming.length}</span></h3>${rq.incoming.map(u => personRow(u)).join('')}</div>` : ''}
    <div class="card"><h3>Your friends <span class="muted" style="font-weight:500">${fr.users.length}</span></h3>${fr.users.length ? fr.users.map(u => personRow(u)).join('') : '<p class="muted" style="margin:0">No friends yet. Send a request to someone from the suggestions below, or search for a username.</p>'}</div>
    ${rq.outgoing.length ? `<div class="card"><h3>Requests you sent</h3>${rq.outgoing.map(u => personRow(u)).join('')}</div>` : ''}
    <div class="card"><h3>People you may know<span class="tag">Graph + Max Heap</span></h3>${sg.users.length ? sg.users.map(u => personRow(u, `<span>${u.score} mutual</span>`)).join('') : '<p class="muted" style="margin:0">Suggestions come from friends of your friends. Make a friend and they will show up.</p>'}</div>`;
}

async function pageNotifications(v) {
  const j = await api('GET', '/api/notifications');
  const text = n => ({
    friend_request: 'sent you a friend request',
    request_accepted: 'accepted your friend request',
    like: 'liked your post',
    comment: 'commented on your post'
  }[n.type] || n.type);
  const ic = { friend_request: 'users', request_accepted: 'check', like: 'heart', comment: 'comment' };
  v.innerHTML = `<h1 class="page-title">Notifications</h1>` + (j.notifications.length ? `<div class="card" style="padding:8px">${j.notifications.map(n => {
    const href = n.postId ? `#/post/${n.postId}` : (n.type === 'friend_request' ? '#/friends' : profileLink(n.actor));
    return `<a class="notif ${n.read ? '' : 'new'}" href="${href}"><span class="ic ${n.type}">${icon(ic[n.type] || 'bell')}</span>${av(n.actor, 36)}<div class="grow"><b>${esc(n.actor.displayName)}</b> ${text(n)}<div class="muted" style="font-size:13px">${esc(ago(n.createdAt))}</div></div>${n.read ? '' : '<span class="dot"></span>'}</a>`;
  }).join('')}</div>` : empty('All caught up', 'Likes, comments and friend requests will show up here.'));
  if (me.unread) { await api('POST', '/api/notifications/read'); setBadge(0); }
}

async function pageExplore(v) {
  const [st, tr, pop, com, dir] = await Promise.all([api('GET', '/api/stats'), api('GET', '/api/trending?limit=5'), api('GET', '/api/popular?limit=5'),
    api('GET', '/api/communities'), api('GET', '/api/directory?limit=50')]);
  const max = Math.max(1, ...pop.users.map(u => u.score));
  v.innerHTML = `<h1 class="page-title">Explore</h1>
    <div class="statrow">${[['users', 'People'], ['friendships', 'Friendships'], ['posts', 'Posts'], ['likes', 'Likes'], ['comments', 'Comments']].map(([k, l]) => `<div class="stat"><b>${st[k]}</b><span>${l}</span></div>`).join('')}</div>
    <div class="grid2">
      <div class="card"><h3>${icon('flame')} Trending posts<span class="tag">Max Heap</span></h3>${tr.posts.length ? tr.posts.map(miniPost).join('') : '<p class="muted">No posts yet.</p>'}</div>
      <div class="card"><h3>Most connected<span class="tag">Max Heap</span></h3>${pop.users.map((u, i) => `<div class="rank"><span class="n">${i + 1}</span>${av(u, 34)}<div class="grow"><a href="${profileLink(u)}"><b class="ellip">${esc(u.displayName)}</b></a><div class="bar" style="width:${Math.max(4, u.score / max * 100)}%"></div></div><span class="muted">${u.score}</span></div>`).join('')}</div>
      <div class="card"><h3>Degrees of separation<span class="tag">BFS + Queue</span></h3><form class="row" data-form="degrees"><input class="inp" name="to" placeholder="Username to reach" autocomplete="off" required><button class="btn primary">Find path</button></form><div id="deg-out"></div></div>
      <div class="card"><h3>Friend groups<span class="tag">DFS + Stack</span></h3><p class="note" style="margin:0 0 10px">${com.count} separate ${com.count === 1 ? 'group' : 'groups'} in the network</p>${com.groups.map(g => `<div style="margin-bottom:10px"><div class="muted" style="font-size:13px;margin-bottom:6px">Group ${g.group} (${g.members.length})</div><div class="chips">${g.members.slice(0, 8).map(u => `<a class="chip" href="${profileLink(u)}">${av(u, 22)}${esc(u.displayName)}</a>`).join('')}${g.members.length > 8 ? `<span class="chip">+${g.members.length - 8}</span>` : ''}</div></div>`).join('')}</div>
    </div>
    <div class="card"><h3>Rankings<span class="tag">Bubble sort</span></h3><div class="row" style="flex-wrap:wrap;gap:10px"><div class="seg" id="rk-kind"><button class="on" data-act="rank" data-kind="users">People by friends</button><button data-act="rank" data-kind="posts">Posts by likes</button></div><div class="seg" id="rk-order"><button class="on" data-act="rank-order" data-order="desc">Most</button><button data-act="rank-order" data-order="asc">Least</button></div></div><div id="rank-out" style="margin-top:12px"></div></div>
    <div class="card"><h3>Search posts<span class="tag">Linear search</span></h3><form class="row" data-form="postsearch"><input class="inp" name="q" placeholder="Search words inside posts" autocomplete="off" required><button class="btn primary">Search</button></form><div id="ps-out"></div></div>
    <div class="card"><h3>All people, A to Z<span class="tag">BST in-order</span></h3>${dir.users.map(u => personRow(u)).join('')}</div>`;
  await loadRank();
}
let rankKind = 'users', rankOrder = 'desc';
async function loadRank() {
  const out = $('#rank-out');
  if (!out) return;
  const j = await api('GET', `/api/rankings/${rankKind}?order=${rankOrder}`);
  const note = `<p class="note">Sorted with bubble sort: ${j.passes} passes, ${j.swaps} swaps.</p>`;
  if (rankKind === 'users') out.innerHTML = j.users.slice(0, 10).map((u, i) => `<div class="rank"><span class="n">${i + 1}</span>${av(u, 32)}<a class="grow ellip" href="${profileLink(u)}"><b>${esc(u.displayName)}</b></a><span class="muted">${u.score} ${u.score === 1 ? 'friend' : 'friends'}</span></div>`).join('') + note;
  else out.innerHTML = (j.posts.length ? j.posts.slice(0, 10).map(miniPost).join('') : '<p class="muted">No posts yet.</p>') + note;
}

/* ------------------------------------------------------------ actions */
async function toggleComments(art, forceOpen) {
  const box = $('.comments', art);
  if (!box.hidden && !forceOpen) { box.hidden = true; return; }
  const id = art.dataset.post;
  const j = await api('GET', `/api/posts/${id}/comments`);
  box.innerHTML = commentsHtml(j.comments, id);
  box.hidden = false;
}
async function refreshPost(id) {
  const p = await api('GET', '/api/posts/' + id);
  $$(`[data-post="${id}"]`).forEach(a => {
    const open = !$('.comments', a).hidden;
    const t = document.createElement('div');
    t.innerHTML = postCard(p);
    a.replaceWith(t.firstElementChild);
    if (open) toggleComments($(`[data-post="${id}"]`), true);
  });
}
function afterFriendChange() {
  refreshRail();
  if (currentRoute !== '#/' && currentRoute !== '') route();
}

const FRIEND_ACTIONS = {
  'fr-send': u => api('POST', '/api/friends/requests', { username: u }).then(() => toast('Friend request sent', 'good')),
  'fr-cancel': u => api('DELETE', '/api/friends/requests/' + u).then(() => toast('Request cancelled')),
  'fr-accept': u => api('POST', `/api/friends/requests/${u}/accept`).then(() => toast('You are now friends', 'good')),
  'fr-reject': u => api('POST', `/api/friends/requests/${u}/reject`).then(() => toast('Request declined')),
  unfriend: async u => { if (await confirmDialog('Remove @' + u + ' from your friends?', 'Remove')) await api('DELETE', '/api/friends/' + u); else throw new Error(''); }
};

document.addEventListener('click', async ev => {
  const t = ev.target.closest('[data-act],[data-auth],[data-go]');
  if (!ev.target.closest('.search')) $$('.results').forEach(r => r.hidden = true);
  if (!t) return;
  try {
    if (t.dataset.auth) { renderAuth(t.dataset.auth); return; }
    if (t.dataset.go) { location.hash = t.dataset.go; return; }
    const act = t.dataset.act, id = t.dataset.id;
    if (FRIEND_ACTIONS[act]) {
      try { await FRIEND_ACTIONS[act](t.dataset.u); } catch (e) { if (e.message) throw e; return; }
      afterFriendChange(); return;
    }
    switch (act) {
      case 'logout': await api('POST', '/api/auth/logout'); me = null; location.hash = '#/'; renderAuth('login'); break;
      case 'undo': {
        const j = await api('POST', '/api/undo');
        toast(j.message, j.ok ? 'good' : '');
        if (j.ok) { refreshRail(); route(); }
        break;
      }
      case 'like': {
        const art = t.closest('[data-post]');
        const liked = t.classList.contains('on');
        const p = await api(liked ? 'DELETE' : 'POST', `/api/posts/${id}/like`);
        setPostStats(p);
        break;
      }
      case 'comments': await toggleComments(t.closest('[data-post]')); break;
      case 'comment-del': {
        const j = await api('DELETE', `/api/posts/${id}/comments/${t.dataset.cid}`);
        const art = t.closest('[data-post]');
        $('.comments', art).innerHTML = commentsHtml(j.comments, id);
        setPostStats(j.post);
        break;
      }
      case 'post-edit': {
        const art = t.closest('[data-post]'), body = $('.body', art);
        if ($('textarea', art)) return;
        const cur = body.textContent;
        body.outerHTML = `<div class="editbox"><textarea class="inp" dir="auto" maxlength="2000">${esc(cur)}</textarea><div class="row" style="justify-content:flex-end;margin-top:8px"><button class="btn sm" data-act="edit-cancel" data-id="${id}">Cancel</button><button class="btn sm primary" data-act="edit-save" data-id="${id}">Save</button></div></div>`;
        $('textarea', art).focus();
        break;
      }
      case 'edit-cancel': await refreshPost(id); break;
      case 'edit-save': {
        const art = t.closest('[data-post]');
        await api('PUT', '/api/posts/' + id, { content: $('textarea', art).value });
        toast('Post updated', 'good');
        await refreshPost(id);
        break;
      }
      case 'post-del': {
        if (!(await confirmDialog('Delete this post? This cannot be undone.'))) return;
        await api('DELETE', '/api/posts/' + id);
        $$(`[data-post="${id}"]`).forEach(a => (a.parentElement.matches('#feed > div, #ptab > div') ? a.parentElement : a).remove());
        toast('Post deleted');
        if (location.hash.startsWith('#/post/')) location.hash = '#/';
        refreshRail();
        break;
      }
      case 'c-post': await submitPost(t); break;
      case 'c-rm': clearComposerImage(); break;
      case 'more': await loadFeed(false); break;
      case 'edit-profile': editProfileDialog(); break;
      case 'rank': rankKind = t.dataset.kind; $$('#rk-kind button').forEach(b => b.classList.toggle('on', b === t)); await loadRank(); break;
      case 'rank-order': rankOrder = t.dataset.order; $$('#rk-order button').forEach(b => b.classList.toggle('on', b === t)); await loadRank(); break;
    }
  } catch (e) {
    if (e.status === 401) { me = null; renderAuth('login'); return; }
    if (e.message) toast(e.message, 'bad');
  }
});

document.addEventListener('submit', async ev => {
  const f = ev.target.closest('form[data-form]');
  if (!f) return;
  ev.preventDefault();
  const kind = f.dataset.form, d = Object.fromEntries(new FormData(f));
  try {
    if (kind === 'login' || kind === 'register') {
      $('#auth-err').textContent = '';
      try {
        const j = await api('POST', kind === 'login' ? '/api/auth/login' : '/api/auth/register', d);
        setMe(j);
        location.hash = '#/';
        renderShell();
        route();
      } catch (e) { $('#auth-err').textContent = e.message; }
    } else if (kind === 'comment') {
      if (!d.text.trim()) return;
      const j = await api('POST', `/api/posts/${f.dataset.id}/comments`, { text: d.text });
      const art = f.closest('[data-post]');
      $('.comments', art).innerHTML = commentsHtml(j.comments, f.dataset.id);
      setPostStats(j.post);
      $('.comments input', art).focus();
    } else if (kind === 'degrees') {
      const j = await api('GET', '/api/degrees?' + qs({ to: d.to.replace(/^@/, '') }));
      $('#deg-out').innerHTML = j.found ? `<div class="path">${j.path.map((u, i) => `${i ? `<span class="arrow">${icon('users').replace('<svg', '<svg style="width:16px;height:16px"')}</span>` : ''}<a class="chip" href="${profileLink(u)}">${av(u, 22)}${esc(u.displayName)}</a>`).join('')}</div><p class="note">${j.steps === 0 ? 'That is you!' : j.steps === 1 ? 'You are direct friends (1 step).' : j.steps + ' steps apart.'}</p>` : '<p class="note">No connection yet. These two are in different friend groups.</p>';
    } else if (kind === 'postsearch') {
      const j = await api('GET', '/api/search/posts?' + qs({ q: d.q }));
      $('#ps-out').innerHTML = (j.posts.length ? j.posts.map(miniPost).join('') : '<p class="note">No posts contain that word.</p>') + `<p class="note">Linear search checked ${j.comparisons} posts.</p>`;
    } else if (kind === 'profile') {
      const j = await api('PUT', '/api/me/profile', { displayName: d.displayName, bio: d.bio });
      setMe(j);
      $('#modal-root').innerHTML = '';
      toast('Profile saved', 'good');
      renderShell();
      route();
    }
  } catch (e) {
    if (e.status === 401) { me = null; renderAuth('login'); return; }
    toast(e.message, 'bad');
  }
});

/* composer */
let composerFile = null;
function clearComposerImage() {
  composerFile = null;
  const prev = $('#c-prev'); if (prev) prev.hidden = true;
  const f = $('#c-file'); if (f) f.value = '';
  syncComposer();
}
function syncComposer() {
  const ta = $('#c-text'); if (!ta) return;
  $('#c-count').textContent = ta.value.length + ' / 2000';
  $('#c-post').disabled = !ta.value.trim() && !composerFile;
}
async function submitPost(btn) {
  btn.disabled = true;
  try {
    let image = '';
    if (composerFile) image = (await upload('/api/upload', composerFile)).path;
    const p = await api('POST', '/api/posts', { content: $('#c-text').value, image });
    const feed = $('#feed');
    if (feed.querySelector('.empty')) feed.innerHTML = '';
    feed.insertAdjacentHTML('afterbegin', `<div style="margin-top:14px">${postCard(p)}</div>`);
    $('#c-text').value = '';
    clearComposerImage();
    toast('Posted', 'good');
    refreshRail();
  } catch (e) { toast(e.message, 'bad'); }
  syncComposer();
}
function editProfileDialog() {
  modal(`<h3>Edit profile</h3><form data-form="profile"><label class="field"><span>Display name</span><input class="inp" name="displayName" maxlength="40" value="${esc(me.displayName)}" required></label>
    <label class="field"><span>Bio</span><textarea class="inp" name="bio" dir="auto" maxlength="300">${esc(me.bio || '')}</textarea></label>
    <div class="acts"><button type="button" class="btn" onclick="this.closest('.overlay').remove()">Cancel</button><button class="btn primary">Save</button></div></form>`);
}

document.addEventListener('input', ev => {
  if (ev.target.id === 'c-text') syncComposer();
  const box = ev.target.closest('.search');
  if (box && ev.target.tagName === 'INPUT') {
    clearTimeout(box._t);
    box._t = setTimeout(async () => {
      const term = ev.target.value.trim(), res = $('.results', box);
      if (!term) { res.hidden = true; return; }
      try {
        const j = await api('GET', '/api/search/users?' + qs({ q: term, limit: 8 }));
        res.innerHTML = j.users.length ? j.users.map(u => personRow(u)).join('') : '<p class="muted" style="margin:10px">No usernames start with that.</p>';
        res.hidden = false;
      } catch (e) { /* ignore */ }
    }, 160);
  }
});
document.addEventListener('change', async ev => {
  const t = ev.target;
  if (t.id === 'c-file' && t.files[0]) {
    composerFile = t.files[0];
    if (composerFile.size > 5 * 1024 * 1024) { toast('Image must be under 5 MB', 'bad'); clearComposerImage(); return; }
    const prev = $('#c-prev');
    try { $('img', prev).src = URL.createObjectURL(composerFile); } catch (e) { /* no preview */ }
    prev.hidden = false;
    syncComposer();
  } else if (t.id === 'av-file' && t.files[0]) {
    try {
      const j = await upload('/api/me/avatar', t.files[0]);
      setMe(j); toast('Photo updated', 'good'); renderShell(); route();
    } catch (e) { toast(e.message, 'bad'); }
  }
});
document.addEventListener('keydown', ev => {
  if (ev.key === 'Enter' && (ev.ctrlKey || ev.metaKey) && ev.target.id === 'c-text') { const b = $('#c-post'); if (b && !b.disabled) b.click(); }
  if (ev.key === 'Escape') { $$('.overlay').forEach(o => o.remove()); $$('.results').forEach(r => r.hidden = true); }
});

/* ------------------------------------------------------------ boot */
window.addEventListener('hashchange', () => { $$('.results').forEach(r => r.hidden = true); route(); window.scrollTo(0, 0); });
(async function boot() {
  try { setMe(await api('GET', '/api/me')); renderShell(); } catch (e) { me = null; }
  await route();
  setInterval(async () => {
    if (!me || document.hidden) return;
    try { const j = await api('GET', '/api/me'); if (j.unread !== me.unread) setBadge(j.unread); } catch (e) { /* offline */ }
  }, 20000);
})();
