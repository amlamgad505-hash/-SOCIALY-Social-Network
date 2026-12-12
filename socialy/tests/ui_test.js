// Browser-level test: runs the real web/app.js inside jsdom against the real C++ server.
// usage: node tests/ui_test.js http://127.0.0.1:8099   (needs: npm i jsdom)
const { JSDOM } = require('jsdom');
const fs = require('fs'), path = require('path');
const BASE = process.argv[2] || 'http://127.0.0.1:8099';
const html = fs.readFileSync(path.join(__dirname, '..', 'web', 'index.html'), 'utf8');
const js = fs.readFileSync(path.join(__dirname, '..', 'web', 'app.js'), 'utf8');
let pass = 0, fail = 0;
const ok = (c, l) => { if (c) pass++; else { fail++; console.log('FAIL:', l); } };
const sleep = ms => new Promise(r => setTimeout(r, ms));

async function openBrowser(name) {
  let sid = null;
  const dom = new JSDOM(html.replace('<script src="app.js"></script>', ''), { url: BASE + '/', runScripts: 'outside-only', pretendToBeVisual: true });
  const w = dom.window;
  w.fetch = async (url, opts = {}) => {
    const headers = Object.assign({}, opts.headers || {});
    let body = opts.body;
    if (body && body.constructor && body.constructor.name === 'URLSearchParams') { body = body.toString(); headers['Content-Type'] = 'application/x-www-form-urlencoded;charset=UTF-8'; }
    if (sid) headers.Cookie = 'sid=' + sid;
    const r = await fetch(new URL(url, BASE), { method: opts.method || 'GET', headers, body });
    const sc = r.headers.get('set-cookie');
    if (sc && sc.startsWith('sid=')) sid = sc.split(';')[0].slice(4) || null;
    return r;
  };
  w.scrollTo = () => {};
  const errors = [];
  w.addEventListener('error', e => errors.push(e.message));
  w.eval(js);
  const b = {
    name, w, d: w.document, errors,
    $: s => w.document.querySelector(s), $$: s => Array.from(w.document.querySelectorAll(s)),
    text: () => w.document.body.textContent.replace(/\s+/g, ' '),
    async until(fn, what, ms = 4000) { const t = Date.now(); while (Date.now() - t < ms) { try { if (fn()) return true; } catch (e) {} await sleep(25); } ok(false, `${name}: timeout waiting for ${what}`); return false; },
    set(sel, val) { const el = b.$(sel); el.value = val; el.dispatchEvent(new w.Event('input', { bubbles: true })); },
    click(sel) { const el = typeof sel === 'string' ? b.$(sel) : sel; if (!el) { ok(false, `${name}: no element ${sel}`); return; } el.dispatchEvent(new w.MouseEvent('click', { bubbles: true, cancelable: true })); },
    submit(sel) { b.$(sel).dispatchEvent(new w.Event('submit', { bubbles: true, cancelable: true })); },
    go(hash) { w.location.hash = hash; },
    btn(label) { return b.$$('button').find(x => x.textContent.trim() === label); }
  };
  await sleep(150);
  return b;
}

async function signup(b, user, display, pw) {
  b.click('[data-auth="signup"]');
  await b.until(() => b.$('form[data-form="register"]'), 'signup form');
  b.$('input[name=displayName]').value = display; b.$('input[name=username]').value = user; b.$('input[name=password]').value = pw;
  b.submit('form[data-form="register"]');
  await b.until(() => b.$('.shell'), `${user} signs up and sees the app shell`);
}

(async () => {
  const stamp = Date.now().toString(36).slice(-5);
  const ua = 'ann' + stamp, ub = 'ben' + stamp;
  const A = await openBrowser('A');
  ok(A.$('.auth') && /Welcome back/.test(A.text()), 'logged-out visitor sees login screen');
  // wrong password
  A.$('input[name=username]').value = 'nobody'; A.$('input[name=password]').value = 'secretpw'; A.submit('form[data-form="login"]');
  await A.until(() => /Wrong username or password/.test(A.text()), 'login error message');
  await signup(A, ua, 'Ann Example', 'secret1');
  ok(/Ann Example/.test(A.text()) && A.$('#c-text'), 'A is in, composer visible');
  await A.until(() => /Your feed is quiet/.test(A.text()), 'empty feed message');

  const B = await openBrowser('B');
  await signup(B, ub, 'Ben Example', 'secret2');

  // A finds B via Trie search and sends a request
  A.set('.rail .search input', ub.slice(0, 4));
  await A.until(() => /Add friend/.test(A.$('.rail .results').textContent) && !A.$('.rail .results').hidden, 'search results show Ben');
  A.click('.rail .results [data-act="fr-send"]');
  await A.until(() => /Friend request sent/.test(A.text()), 'toast: request sent');
  A.go('#/friends');
  await A.until(() => /Requests you sent/.test(A.text()) && /Requested/.test(A.text()), 'A sees Requested state');
  ok(!/Your friends[^]*Ben Example[^]*Requests you sent/.test(A.$('#view').textContent.replace(/\s+/g, ' ')), 'Ben is NOT a friend yet');

  // B sees the notification + accepts
  B.go('#/friends');
  await B.until(() => /Friend requests/.test(B.text()) && B.$('[data-act="fr-accept"]'), 'B sees incoming request');
  B.click('[data-act="fr-accept"]');
  await B.until(() => /You are now friends/.test(B.text()), 'B accepts');
  await B.until(() => /Your friends\s*1/.test(B.text()), 'B friends list has 1');

  // A posts, edits, comments
  A.go('#/');
  await A.until(() => A.$('#c-text'), 'home composer');
  ok(A.$('#c-post').disabled, 'post button disabled while empty');
  A.set('#c-text', 'Hello from the UI test <b>bold?</b> مرحبا');
  ok(!A.$('#c-post').disabled, 'post button enabled after typing');
  A.click('#c-post');
  await A.until(() => A.$('#feed [data-post]'), 'new post appears in feed');
  ok(/Hello from the UI test <b>bold\?<\/b>/.test(A.$('#feed .body').textContent) && !A.$('#feed .body b'), 'post text is escaped (no HTML injection)');
  const pid = A.$('#feed [data-post]').dataset.post;
  await sleep(1300); // 'edited' badge needs updatedAt > createdAt + 1s
  A.click(`[data-post="${pid}"] [data-act="post-edit"]`);
  await A.until(() => A.$(`[data-post="${pid}"] textarea`), 'edit box');
  A.$(`[data-post="${pid}"] textarea`).value = 'Edited post text';
  A.click(`[data-post="${pid}"] [data-act="edit-save"]`);
  await A.until(() => /Edited post text/.test(A.$(`[data-post="${pid}"] .body`).textContent) && /edited/.test(A.$(`[data-post="${pid}"]`).textContent), 'post edited and marked edited');
  A.click(`[data-post="${pid}"] [data-act="comments"]`);
  await A.until(() => A.$(`[data-post="${pid}"] .cform`), 'comment box opens');
  A.$(`[data-post="${pid}"] .cform input`).value = 'my own comment';
  A.submit(`[data-post="${pid}"] .cform`);
  await A.until(() => /my own comment/.test(A.$(`[data-post="${pid}"] .comments`).textContent) && A.$(`[data-post="${pid}"] .ccount`).textContent === '1', 'comment added, counter = 1');

  // B sees it in the feed (friends only), likes it and comments
  B.go('#/'); await B.until(() => B.$('#c-text'), 'B home');
  await B.until(() => B.$(`[data-post="${pid}"]`), 'B sees A\'s post in feed');
  B.click(`[data-post="${pid}"] [data-act="like"]`);
  await B.until(() => B.$(`[data-post="${pid}"] .like.on`) && B.$(`[data-post="${pid}"] .like span`).textContent === '1', 'B likes: heart on, count 1');
  B.click(`[data-post="${pid}"] [data-act="like"]`);
  await B.until(() => !B.$(`[data-post="${pid}"] .like.on`) && B.$(`[data-post="${pid}"] .like span`).textContent === '0', 'B unlikes: count 0');
  B.click(`[data-post="${pid}"] [data-act="like"]`);
  await B.until(() => B.$(`[data-post="${pid}"] .like.on`), 'B likes again');
  B.click(`[data-post="${pid}"] [data-act="comments"]`);
  await B.until(() => B.$(`[data-post="${pid}"] .cform`), 'B comment box');
  ok(!B.$(`[data-post="${pid}"] [data-act="post-edit"]`) && !B.$(`[data-post="${pid}"] [data-act="post-del"]`), 'B has no edit/delete buttons on A\'s post');
  ok(!B.$(`[data-post="${pid}"] [data-act="comment-del"]`), 'B cannot delete A\'s comment');
  B.$(`[data-post="${pid}"] .cform input`).value = 'nice post from Ben';
  B.submit(`[data-post="${pid}"] .cform`);
  await B.until(() => /nice post from Ben/.test(B.$(`[data-post="${pid}"] .comments`).textContent), 'B comment shown');
  B.click(`[data-post="${pid}"] [data-act="comment-del"]`);
  await B.until(() => !/nice post from Ben/.test(B.$(`[data-post="${pid}"] .comments`).textContent), 'B deletes own comment');
  B.$(`[data-post="${pid}"] .cform input`).value = 'second Ben comment';
  B.submit(`[data-post="${pid}"] .cform`);
  await B.until(() => /second Ben comment/.test(B.text()), 'B comment again');

  // A gets notifications (polling endpoint is hit when navigating)
  A.go('#/notifications');
  await A.until(() => /liked your post/.test(A.text()) && /commented on your post/.test(A.text()) && /accepted your friend request/.test(A.text()), 'A notifications: like, comment, accepted');
  await A.until(() => A.$('[data-badge]').hidden, 'badge cleared after reading');

  // profile + edit
  A.go('#/u/' + ua);
  await A.until(() => /Edit profile/.test(A.text()), 'own profile');
  A.click('[data-act="edit-profile"]');
  await A.until(() => A.$('form[data-form="profile"]'), 'profile dialog');
  A.$('form[data-form="profile"] textarea').value = 'I love graphs';
  A.submit('form[data-form="profile"]');
  await A.until(() => /I love graphs/.test(A.text()), 'bio saved');
  B.go('#/u/' + ua);
  await B.until(() => /Friends/.test(B.text()) && /I love graphs/.test(B.text()) && B.$('[data-act="unfriend"]'), 'B sees A\'s profile as friend');

  // explore (all data-structure widgets)
  A.go('#/explore');
  await A.until(() => /Bubble sort/.test(A.text()) && /passes/.test(A.$('#rank-out').textContent), 'explore + rankings');
  for (const tag of ['Max Heap', 'BFS + Queue', 'DFS + Stack', 'Linear search', 'BST in-order']) ok(A.text().includes(tag), 'explore shows ' + tag);
  A.$('form[data-form="degrees"] input').value = ub; A.submit('form[data-form="degrees"]');
  await A.until(() => /direct friends/.test(A.$('#deg-out').textContent), 'degrees of separation = 1');
  A.$('form[data-form="postsearch"] input').value = 'edited'; A.submit('form[data-form="postsearch"]');
  await A.until(() => /Linear search checked/.test(A.$('#ps-out').textContent) && /Edited post text/.test(A.$('#ps-out').textContent), 'post search finds the post');
  A.click('[data-kind="posts"]');
  await A.until(() => /Edited post text/.test(A.$('#rank-out').textContent), 'rank posts by likes');

  // undo (B's last undoable action = like) and friends removal flow
  B.click('[data-act="undo"]');
  await B.until(() => /Removed like|Re-liked|Could not undo|Nothing to undo|Cancelled|Removed/.test(B.$('#toasts').textContent), 'undo gives feedback');
  B.go('#/u/' + ua);
  await B.until(() => B.$('[data-act="unfriend"]'), 'unfriend button');
  B.click('[data-act="unfriend"]');
  await B.until(() => B.$('.dialog [data-x="yes"]'), 'confirm dialog opens');
  B.click('.dialog [data-x="yes"]');
  await B.until(() => B.$('[data-act="fr-send"]'), 'after unfriend the button becomes Add friend');

  // A deletes the post
  A.go('#/'); await A.until(() => A.$(`[data-post="${pid}"]`), 'A feed has the post');
  A.click(`[data-post="${pid}"] [data-act="post-del"]`);
  await A.until(() => A.$('.dialog [data-x="yes"]'), 'delete confirm dialog');
  A.click('.dialog [data-x="yes"]');
  await A.until(() => /Post deleted/.test(A.text()) && !A.$(`[data-post="${pid}"]`), 'post deleted');

  // logout / login again
  A.click('[data-act="logout"]');
  await A.until(() => A.$('.auth'), 'logout shows login');
  A.$('input[name=username]').value = ua.toUpperCase(); A.$('input[name=password]').value = 'secret1'; A.submit('form[data-form="login"]');
  await A.until(() => A.$('.shell') && /Ann Example/.test(A.text()), 'login again works');
  ok(A.errors.length === 0 && B.errors.length === 0, 'no JS errors: ' + A.errors.concat(B.errors).join(' | '));
  console.log(`ui: ${pass} passed, ${fail} failed`);
  process.exit(fail ? 1 : 0);
})().catch(e => { console.log('CRASH', e); process.exit(2); });
