// TikTok en version « écran de téléphone » : ce que montre TikTok remplit la page, le reste est caché dessous.
// TikTok.asi l'ajoute à chaque page et lui parle par __tt(commande, valeur). Elle répond par chrome.webview.postMessage.
//
// Tout ce qui s'affiche vient de la page de TikTok, avec le compte qui y est connecté. Rien n'est écrit, envoyé ni noté dans un journal.
(() => {
  'use strict';
  if (window.top !== window || window.__tt) return;
  if (!/(^|\.)tiktok\.com$/.test(location.hostname)) return;

  const host = window.chrome && window.chrome.webview;
  const say = (text) => { try { host && host.postMessage(text); } catch (_) { /* pas dans TikTok.asi */ } };
  const all = (what, root) => Array.from((root || document).querySelectorAll(what));
  const one = (what, root) => (root || document).querySelector(what);
  const wait = (ms) => new Promise((done) => setTimeout(done, ms));

  // ---- état ------------------------------------------------------------------
  const HOME = 0, FRIENDS = 1, MESSAGES = 2, PROFILE = 3;
  const set = { open: false, shown: false, paused: false, muted: false, volume: 1, tab: -1 };  // shown : à l'écran, même si rien ne joue
  let now = null;          // la vidéo affichée
  let moving = false;      // un changement de vidéo est en cours
  let lost = 0;            // depuis quand il n'y a rien à montrer
  let revived = 0;         // relances de suite d'une vidéo que la page a mise en pause
  let view = 'wait';       // feed, inbox, chat, profile, check, empty, note, wait

  // La page où l'on est, d'après son adresse. (TikTok peut mettre une langue devant : /fr/foryou.)
  const kind = () => {
    const p = location.pathname.replace(/^\/[a-z]{2}(-[A-Za-z]{2,4})?(?=\/|$)/, '') || '/';
    return /^\/(login|signup)/.test(p) ? 'login' : /^\/friends/.test(p) ? 'friends' : /^\/@[^/]+\/?$/.test(p) ? 'profile' : /^\/[^@]*messages/.test(p) ? 'messages' : 'feed';
  };

  // ---- ce qui s'affiche par-dessus -------------------------------------------
  // La « couche du dessus » du navigateur (popover) échappe à toute la mise en page de TikTok : aucun menu, aucune marge n'y change rien.
  // Notre affichage est dessiné pour 540 pixels de large, puis agrandi à la largeur de la page. BAR : la barre d'onglets, en bas.
  const BAR = 90;
  const sheet = (css) => { const s = new CSSStyleSheet(); s.replaceSync(css); return s; };
  const PAGE = `
    [data-tt-now] {
      display: block !important; position: fixed !important; inset: 0 !important; margin: 0 !important; padding: 0 !important; border: 0 !important;
      width: 100vw !important; height: calc(100vh - ${BAR / 5.4}vw) !important; min-width: 0 !important; min-height: 0 !important; max-width: none !important; max-height: none !important;
      background: #000 !important; object-fit: var(--tt-fit, contain) !important; object-position: center !important;
      transform: none !important; opacity: 1 !important; visibility: visible !important; filter: none !important; clip-path: none !important;
      border-radius: 0 !important; z-index: 2147483000 !important;
    }
    [data-tt-now]::backdrop { background: #000 !important; }
    html, body { scrollbar-width: none !important; }
    ::-webkit-scrollbar { display: none !important; }`;
  const OVER = `
    :host { all: initial; display: block !important; position: fixed !important; inset: 0 !important; width: 100vw !important; height: 100vh !important; margin: 0 !important;
      padding: 0 !important; border: 0 !important; background: transparent !important; overflow: hidden !important; pointer-events: none !important; }
    :host(:not(:popover-open)) { visibility: hidden; }
    * { box-sizing: border-box; }
    .hide { opacity: 0 !important; }
    #all { position: absolute; left: 0; top: 0; width: 540px; height: 1080px; transform-origin: 0 0; color: #fff; font: 600 26px/1.3 "Segoe UI", system-ui, sans-serif; overflow: hidden; }
    #all > * { position: absolute; }
    #photo, #copy, #black, #list { left: 0; right: 0; top: 0; width: 540px; height: calc(100% - ${BAR}px); }
    #photo, #copy { object-fit: contain; background: #000; }
    #black { background: #000; transition: opacity .25s; }
    #dots { position: absolute; left: 0; right: 0; top: 50%; text-align: center; height: 24px; }
    #dots i { display: inline-block; width: 18px; height: 18px; margin: 0 9px; border-radius: 50%; background: #fff; animation: beat 1s infinite ease-in-out; }
    #dots i:nth-child(2) { animation-delay: .15s; } #dots i:nth-child(3) { animation-delay: .3s; }
    @keyframes beat { 0%, 70%, 100% { opacity: .25; transform: scale(.75); } 35% { opacity: 1; transform: scale(1); } }
    #note { position: absolute; left: 48px; right: 48px; top: 50%; transform: translateY(-50%); text-align: center; white-space: pre-line; font-size: 27px; font-weight: 500; color: #ffffffd0; }
    #note b { display: block; font-size: 34px; font-weight: 700; color: #fff; margin-bottom: 14px; }

    #shade { left: 0; right: 0; bottom: ${BAR}px; height: 330px; background: linear-gradient(transparent, #000a); }
    #text { left: 22px; width: 416px; bottom: ${BAR + 26}px; text-shadow: 0 0 3px #000b, 0 1px 6px #000a; }
    #who { font-weight: 700; font-size: 30px; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
    #what { margin-top: 5px; font-weight: 500; font-size: 25px; line-height: 1.28; display: -webkit-box; -webkit-line-clamp: 3; -webkit-box-orient: vertical; overflow: hidden; overflow-wrap: anywhere; }
    #side { left: 454px; width: 86px; bottom: ${BAR + 22}px; text-align: center; filter: drop-shadow(0 0 2.5px #000b) drop-shadow(0 1px 5px #0008); }
    #side div { height: 86px; } #side svg { display: block; width: 46px; height: 46px; margin: 0 auto; fill: #fff; }
    #side span { display: block; text-shadow: 0 0 2px #000c; height: 30px; line-height: 29px; font-size: 22px; font-weight: 600; white-space: nowrap; letter-spacing: -.2px; }
    #side .face { height: 88px; } #side .face i { display: block; width: 66px; height: 66px; margin: 0 auto; border-radius: 50%; border: 2.5px solid #fff; background: #3a3a3f; overflow: hidden; }
    #side .face img { display: block; width: 100%; height: 100%; object-fit: cover; }
    #side .on svg { fill: #fe3355; } #side .pop svg { animation: pop .4s; }
    @keyframes pop { 45% { transform: scale(1.35); } }
    #line { left: 0; right: 0; bottom: ${BAR}px; height: 5px; background: #fff4; } #done { width: 0; height: 100%; background: #fff; }

    #list { background: #000; overflow: hidden; }
    #head { height: 82px; display: flex; align-items: center; justify-content: center; gap: 14px; font-size: 30px; font-weight: 700; border-bottom: 1px solid #ffffff22; padding: 0 24px; }
    #head img, .row img, .row u { border-radius: 50%; object-fit: cover; background: #3a3a3f; flex: none; } #head img { width: 46px; height: 46px; }
    #head span { overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }
    #body { height: calc(100% - 82px); overflow: hidden; } #body.full { height: 100%; }
    .row { display: flex; align-items: center; gap: 16px; height: 98px; padding: 0 20px 0 18px; border-left: 6px solid transparent; }
    .row.pick { background: #ffffff2b; border-color: #fff; } .row img, .row u { width: 64px; height: 64px; display: block; }
    .row p { flex: 1; min-width: 0; margin: 0; } .row b, .row span { display: block; overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }
    .row b { font-size: 26px; font-weight: 600; } .row span { font-size: 22px; font-weight: 400; color: #ffffff99; } .row.new b { font-weight: 800; } .row.new span { color: #fff; font-weight: 600; }
    .row em { flex: none; text-align: right; font-style: normal; font-size: 19px; font-weight: 400; color: #ffffff80; }
    .row em i { display: block; width: max-content; min-width: 28px; height: 28px; margin: 5px 0 0 auto; padding: 0 8px; border-radius: 14px; background: #fe3355; color: #fff; font: 700 19px/27px "Segoe UI", sans-serif; text-align: center; }
    .said { display: flex; padding: 7px 20px; } .said p { margin: 0; max-width: 76%; padding: 11px 18px; border-radius: 22px; background: #2b2b30; font-size: 24px; font-weight: 400; white-space: pre-line; overflow-wrap: anywhere; }
    .said.mine { justify-content: flex-end; } .said.mine p { background: #2f6fed; } .said.mid { justify-content: center; } .said.mid p { background: none; color: #ffffff80; font-size: 19px; text-align: center; padding: 4px; }
    .said p img { display: block; max-width: 300px; max-height: 340px; border-radius: 12px; margin: 4px 0; }
    #me { text-align: center; padding: 34px 26px 22px; } #me img { width: 124px; height: 124px; border-radius: 50%; object-fit: cover; background: #3a3a3f; }
    #me b { display: block; font-size: 32px; font-weight: 700; margin-top: 8px; } #me small { display: block; font-size: 23px; font-weight: 500; color: #ffffffa0; }
    #me ul { display: flex; justify-content: center; gap: 44px; list-style: none; margin: 18px 0 0; padding: 0; } #me li { font-size: 20px; font-weight: 400; color: #ffffffa0; } #me li strong { display: block; font-size: 28px; font-weight: 700; color: #fff; }
    #me p { margin: 16px 10px 0; font-size: 22px; font-weight: 400; white-space: pre-line; display: -webkit-box; -webkit-line-clamp: 4; -webkit-box-orient: vertical; overflow: hidden; }
    #grid { display: grid; grid-template-columns: repeat(3, 1fr); gap: 3px; } #grid div { position: relative; height: 238px; background: #1c1c20; overflow: hidden; } #grid img { width: 100%; height: 100%; object-fit: cover; }
    #grid span { position: absolute; left: 9px; bottom: 5px; font-size: 20px; text-shadow: 0 1px 3px #000; }
    .empty { padding: 90px 40px; text-align: center; font-size: 26px; font-weight: 500; color: #ffffffa0; }

    #bar { left: 0; right: 0; bottom: 0; height: ${BAR}px; background: #000; border-top: 1px solid #ffffff26; display: flex; }
    #bar div { flex: 1; position: relative; padding-top: 12px; text-align: center; color: #ffffff85; font-size: 18.5px; font-weight: 500; line-height: 1.2; }
    #bar svg { display: block; width: 38px; height: 38px; margin: 0 auto 3px; fill: none; stroke: currentColor; stroke-width: 1.9; stroke-linejoin: round; stroke-linecap: round; }
    #bar .on { color: #fff; font-weight: 700; } #bar .on svg { fill: currentColor; } #bar .on svg .cut { stroke: #000; }
    #bar .on::before { content: ""; position: absolute; left: 50%; top: 0; width: 46px; height: 4px; margin-left: -23px; border-radius: 0 0 3px 3px; background: #fff; }
    #plus { width: 56px; height: 38px; margin: 5px auto 0; border-radius: 11px; background: #fff; position: relative; } #plus::before, #plus::after { content: ""; position: absolute; left: 50%; top: 50%; background: #000; border-radius: 1px; }
    #plus::before { width: 20px; height: 4px; margin: -2px 0 0 -10px; } #plus::after { width: 4px; height: 20px; margin: -10px 0 0 -2px; }
    #say { left: 50%; top: 44%; transform: translate(-50%, -50%); max-width: 88%; padding: 20px 34px; border-radius: 26px; background: #000b; font-size: 34px; text-align: center; white-space: pre-line; width: max-content; transition: opacity .2s; }`;

  // Des dessins à nous, dans un carré de 24.
  const DRAWN = {
    love: ['M12 21.3C6.9 17 2.5 13.3 2.5 8.7 2.5 5.6 4.9 3.2 7.8 3.2c1.7 0 3.2.8 4.2 2.2 1-1.4 2.5-2.2 4.2-2.2 2.9 0 5.3 2.4 5.3 5.5 0 4.6-4.4 8.3-9.5 12.6z'],
    talk: ['M12 3C6.4 3 2 6.6 2 11.1c0 4.1 3.6 7.4 8.4 8v2.3c0 .6.6.9 1.1.6C16.300 19.300 22 16.200 22 11.100 22 6.600 17.600 3 12 3zM7.500 9.700a1.450 1.450 0 1 1 0 2.900 1.450 1.450 0 0 1 0-2.900zM12 9.700a1.450 1.450 0 1 1 0 2.900 1.450 1.450 0 0 1 0-2.900zM16.500 9.700a1.450 1.450 0 1 1 0 2.900 1.450 1.450 0 0 1 0-2.900z'],
    keep: ['M6.300 2.700h11.400c1 0 1.800.8 1.800 1.800v16.300c0 .8-1 1.300-1.700.8L12 17.300l-5.800 4.300c-.7.5-1.700 0-1.700-.8V4.500c0-1 .8-1.800 1.800-1.800z'],
    send: ['M13 4c0-.8 1-1.300 1.600-.7l7.600 7c.5.4.5 1.100 0 1.500l-7.600 7c-.6.6-1.600.1-1.600-.7v-3.600c-4.800-.2-8 1.300-9.900 4.900-.3.6-1.200.4-1.200-.3C1.800 12.400 5.800 8.100 13 7.700z'],
    home: ['M12 2.900 3.400 9.900c-.4.3-.6.8-.6 1.200v8.400c0 .9.7 1.600 1.600 1.600h15.200c.9 0 1.600-.7 1.600-1.600v-8.400c0-.5-.2-.9-.6-1.200z', '!M12 14v4.500'],
    pals: ['M9 11.300a3.700 3.700 0 1 0 0-7.400 3.700 3.700 0 0 0 0 7.400z', 'M2.300 20.300c0-3.500 3-5.800 6.700-5.800s6.700 2.300 6.700 5.800z', 'M15.800 4.400a3.300 3.300 0 0 1 0 6.500', 'M18.200 14.900c2.200.7 3.600 2.600 3.600 5.400h-2.600'],
    mail: ['M5.200 3.700h13.600c1.400 0 2.500 1.100 2.500 2.500v8.900c0 1.400-1.100 2.500-2.500 2.500h-4.900l-4.700 3.500v-3.500h-4c-1.400 0-2.500-1.100-2.500-2.500V6.200c0-1.400 1.100-2.500 2.500-2.500z', '!M8 10.600h8'],
    self: ['M12 11.400a4.100 4.100 0 1 0 0-8.200 4.100 4.100 0 0 0 0 8.200z', 'M4 20.800c0-4 3.600-6.500 8-6.500s8 2.500 8 6.500z'],
  };
  const SVG = 'http://www.w3.org/2000/svg';
  const drawing = (name) => {
    const s = document.createElementNS(SVG, 'svg');
    s.setAttribute('viewBox', '0 0 24 24');
    for (const d of DRAWN[name]) {
      const p = document.createElementNS(SVG, 'path');
      if (d[0] === '!') p.setAttribute('class', 'cut');
      p.setAttribute('d', d.replace('!', ''));
      p.setAttribute('fill-rule', 'evenodd');
      s.append(p);
    }
    return s;
  };
  const make = (tag, inside, text, kind_of) => {
    const e = document.createElement(tag);
    if (kind_of) e.className = kind_of;
    if (text !== undefined) e.textContent = text;
    if (inside) inside.append(e);
    return e;
  };
  const picture = (inside, src, kind_of) => {
    if (!src) return make('u', inside, undefined, kind_of);
    const i = make('img', inside, undefined, kind_of);
    i.decoding = 'async';
    i.referrerPolicy = 'no-referrer-when-downgrade';
    i.src = src;
    return i;
  };

  let over = null;
  const at = {}, tabs = [], count = {};
  const over_make = () => {
    if (over && over.isConnected) return true;
    const root = document.documentElement;
    if (!root) return false;
    if (!over) {
      document.adoptedStyleSheets = [...document.adoptedStyleSheets, sheet(PAGE)];
      over = document.createElement('div');
      over.id = 'tt-over';
      over.popover = 'manual';
      const inside = over.attachShadow({ mode: 'closed' });
      inside.adoptedStyleSheets = [sheet(OVER)];
      const add = (tag, id, into, hidden) => {
        const e = make(tag, into || inside, undefined, hidden ? 'hide' : '');
        e.id = id;
        at[id] = e;
        return e;
      };
      add('div', 'all');
      add('img', 'photo', at.all, true);
      add('canvas', 'copy', at.all, true);
      add('div', 'shade', at.all, true);
      add('div', 'text', at.all, true); add('div', 'who', at.text); add('div', 'what', at.text);
      // La colonne : le créateur, puis j'aime, commentaires, favoris, partages.
      add('div', 'side', at.all, true);
      at.face = make('i', make('div', at.side, undefined, 'face'));
      for (const name of ['love', 'talk', 'keep', 'send']) { const d = make('div', at.side); d.append(drawing(name)); count[name] = make('span', d); }
      add('div', 'line', at.all, true); add('div', 'done', at.line);
      add('div', 'list', at.all, true); add('div', 'head', at.list); add('div', 'body', at.list);
      add('div', 'black', at.all); add('div', 'dots', at.black); add('div', 'note', at.black, true);
      for (let i = 0; i < 3; ++i) make('i', at.dots);
      add('div', 'bar', at.all);
      for (const [name, label] of [['home', 'Accueil'], ['pals', 'Amis'], [null], ['mail', 'Messages'], ['self', 'Profil']]) {
        const d = make('div', at.bar);
        if (!name) { make('div', d).id = 'plus'; continue; }  // décoratif : jamais choisi, n'ouvre rien
        d.append(drawing(name), label);
        tabs.push(d);
      }
      add('div', 'say', at.all, true);
    }
    root.append(over);
    size();
    light_tab();
    return true;
  };
  const size = () => { const k = innerWidth / 540; at.wide = innerWidth; at.all.style.transform = `scale(${k})`; at.all.style.height = innerHeight / k + 'px'; };
  addEventListener('resize', () => { if (at.all) size(); });
  const show = (name, on) => { if (at[name]) at[name].classList.toggle('hide', !on); };
  // Avant que TikTok.asi ne le dise, l'onglet se devine à l'adresse.
  const light_tab = () => {
    const t = set.tab >= 0 ? set.tab : { friends: FRIENDS, messages: MESSAGES, profile: PROFILE, feed: HOME }[kind()];
    tabs.forEach((e, i) => e.classList.toggle('on', i === t));
  };
  // Le dernier élément ouvert est au-dessus des autres.
  const over_raise = () => {
    if (!over_make()) return;
    try { if (over.matches(':popover-open')) over.hidePopover(); over.showPopover(); } catch (_) { over.style.zIndex = '2147483647'; }
  };
  let saying = 0;
  const toast = (text, ms) => {
    if (!over_make()) return;
    at.say.textContent = text;
    show('say', true);
    clearTimeout(saying);
    saying = setTimeout(() => show('say', false), ms || 1100);
  };
  // L'écran noir : en attente (trois points), ou avec un mot d'explication.
  const cover = (on, title, words) => {
    show('black', on);
    if (!on) return;
    show('dots', !title);
    show('note', !!title);
    if (title) { at.note.textContent = ''; make('b', at.note, title); at.note.append(words || ''); }
  };
  const NOTES = {
    login: ['Connexion nécessaire', { [FRIENDS]: 'Connecte-toi à TikTok pour voir les vidéos de tes amis.', [MESSAGES]: 'Connecte-toi à TikTok pour lire tes messages.', [PROFILE]: 'Connecte-toi à TikTok pour voir ton profil.', [HOME]: 'TikTok demande de te connecter.' }],
    friends: ['Aucune vidéo', 'TikTok ne montre aucune vidéo d\u2019amis pour le moment.'],
    messages: ['Messages indisponibles', 'TikTok n\u2019affiche pas ta messagerie sur cette page.'],
    profile: ['Profil indisponible', 'TikTok n\u2019affiche pas ton profil sur cette page.'],
    net: ['TikTok ne répond pas', 'Vérifie ta connexion Internet.\nNouvel essai…'],
  };
  const note = (name) => { const [title, words] = NOTES[name]; view = 'note'; cover(true, title, typeof words === 'string' ? words : words[Math.max(0, set.tab)]); };

  // ---- les nombres, à la française ---------------------------------------------
  // 5227 -> « 5 227 », 95812 -> « 95,8 K ». TikTok les donne exacts, ou déjà abrégés en anglais (91.1K).
  const shorter = (n, by, unit) => { const v = Math.floor(n / by * 10 + 1e-6) / 10; return `${String(v).replace('.', ',')}\u00a0${unit}`; };
  const french = (n) => n === null || n === undefined || !Number.isFinite(n) || n < 0 ? '' : n >= 1e9 ? shorter(n, 1e9, 'Md') : n >= 1e6 ? shorter(n, 1e6, 'M') : n >= 1e4 ? shorter(n, 1e3, 'K')
    : String(Math.floor(n)).replace(/\B(?=(\d{3})+$)/g, '\u202f');
  const number = (text) => {
    const m = /^([\d.,\s\u00a0\u202f]*\d)\s*([KMB]|Md)?$/i.exec(String(text === null || text === undefined ? '' : text).trim());
    if (!m) return null;
    const by = { k: 1e3, m: 1e6, b: 1e9, md: 1e9 }[(m[2] || '').toLowerCase()], digits = m[1].replace(/[\s\u00a0\u202f]/g, '');
    return by ? Math.round(parseFloat(digits.replace(',', '.')) * by) : parseInt(digits.replace(/[.,]/g, ''), 10);
  };

  // ---- trouver la vidéo en cours ---------------------------------------------
  // TikTok a deux présentations : « cinéma » (Pour toi) : des cartes qui n'ont que la vidéo, et un seul habillage pour toutes ;
  // l'ancienne (Abonnements) : chaque vidéo a son auteur, sa description et ses boutons à côté d'elle.
  const CARD = '[data-e2e="feed-video"]', ITEM = '[data-e2e="recommend-list-item-container"], article';
  const cards = () => { const c = all(CARD); if (c.length > 1) return c; const i = all(ITEM); return i.length ? i : c; };
  const tall_enough = (e) => { const r = e.getBoundingClientRect(); return r.height >= innerHeight * 0.3 && r.width > 80; };
  // Le cadre d'une vidéo. (Une fois en plein écran, elle n'occupe plus sa place : son parent direct peut s'être aplati.)
  const box_of = (v) => {
    for (const e of [v.closest(CARD), v.closest(ITEM)]) if (e && tall_enough(e)) return e;
    for (let p = v.parentElement; p; p = p.parentElement) if (tall_enough(p)) return p;
    return v.parentElement || v;
  };
  // De 0 (hors de l'écran) à 1 (en plein dedans).
  const seen = (e) => {
    const r = e.getBoundingClientRect(), tall = Math.min(r.height, innerHeight);
    return tall < 1 || r.width < 1 ? 0 : Math.max(0, Math.min(r.bottom, innerHeight) - Math.max(r.top, 0)) / tall;
  };
  // Pour une carte sans hauteur à elle : le premier parent qui en a une et ne contient qu'elle.
  const extent = (e) => { for (let p = e; p && (p === e || all(CARD, p).length < 2); p = p.parentElement) if (tall_enough(p)) return p; return e; };
  const pick = () => {
    let best = null, most = 0.35;
    for (const v of all('video')) {
      if (!v.currentSrc && !v.src && !v.srcObject && v.readyState === 0) continue;
      // Sans vidéo d'amis, TikTok propose des comptes, avec de petits extraits : ce n'est pas le fil.
      if (set.tab === FRIENDS && v !== now && !v.closest(CARD) && !v.closest(ITEM) && !tall_enough(v)) continue;
      const part = seen(box_of(v));
      if (part <= 0) continue;
      const score = part + (v.paused ? 0 : 0.3) + (v.readyState > 1 ? 0.1 : 0) + (v === now ? 0.05 : 0);
      if (score > most) { most = score; best = v; }
    }
    return best;
  };
  // Un diaporama n'a pas de vidéo : on montre sa plus grande image.
  const photo_item = () => cards().find((e) => seen(extent(e)) > 0.6 && !one('video', e));
  const pick_photo = () => {
    const item = photo_item();
    let best = null, large = 160 * 160;
    for (const i of item ? all('img', item) : []) {
      if (i.naturalWidth < 200) continue;
      const r = i.getBoundingClientRect(), x = r.left + r.width / 2;
      let frame = i.parentElement;  // le cadre qui cache les autres photos
      while (frame && frame !== item && getComputedStyle(frame).overflowX === 'visible') frame = frame.parentElement;
      const f = (frame || item).getBoundingClientRect();
      if (x < f.left || x > f.right) continue;
      if (r.width * r.height > large) { large = r.width * r.height; best = i; }
    }
    return best;
  };

  // ---- ce que TikTok sait de la vidéo affichée ----------------------------------
  const words = (root, ...names) => {
    for (const name of names) {
      const e = root && one(`[data-e2e="${name}"]`, root), text = e && e.textContent.trim();
      if (text) return text;
    }
    return '';
  };
  const shown = (e) => !!e && e.getBoundingClientRect().width > 0;
  const viewer = () => shown(one('[data-e2e="browse-video"]')) || shown(one('[data-e2e="arrow-right"]')) || shown(one('[data-e2e="arrow-left"]'));
  // La fiche complète de la vidéo (nombres exacts, photo du créateur, déjà aimée ou non), telle que la page l'a reçue pour l'afficher.
  const is_file = (v, id) => !!v && typeof v === 'object' && typeof v.id === 'string' && v.id !== '' && (!id || v.id === id) && !!v.author && !!(v.stats || v.statsV2);
  const file_in = (props, id) => {
    if (!props || typeof props !== 'object') return null;
    if (is_file(props, id)) return props;
    for (const v of Object.values(props)) {
      if (!v || typeof v !== 'object') continue;
      if (is_file(v, id)) return v;
      if (Array.isArray(v)) { const f = id && v.length < 500 ? v.find((x) => is_file(x, id)) : null; if (f) return f; }
      else if (!v.$$typeof && !v.nodeType) for (const x of Object.values(v).slice(0, 60)) if (is_file(x, id)) return x;
    }
    return null;
  };
  const file_of = (e, id) => {
    try {
      let f = null;
      for (let p = e; p && !f; p = p.parentElement) { const key = Object.keys(p).find((k) => k.startsWith('__reactFiber$')); f = key ? p[key] : null; }
      for (let n = 0; f && n < 45; ++n, f = f.return) { const found = file_in(f.memoizedProps, id); if (found) return found; }
    } catch (_) { /* pas lisible : la page elle-même suffit */ }
    return null;
  };
  // Le numéro de la vidéo, écrit sur le cadre de son lecteur.
  const number_of = (card) => { const frame = card.closest('[id^="xgwrapper-"]') || one('[id^="xgwrapper-"]', card); return frame ? frame.id.split('-').pop() : ''; };
  // Là où sont l'auteur, la description et les boutons de la vidéo en cours.
  const dressing = () => {
    if (viewer()) return document;
    const card = now || photo_item(), item = card && card.closest(ITEM);
    if (item && one('[data-e2e="like-icon"], [data-e2e="video-desc"]', item)) return item;
    // (Au plus près de l'habillage commun, assez large pour contenir le bouton « j'aime ».)
    const common = one('[data-e2e="anchoring-chrome-host"]');
    for (let p = common; p; p = p.parentElement) if (one('[data-e2e="like-icon"]', p)) return p;
    return common || (card ? document : null);
  };
  const heart = (root) => { const icon = root && one(viewer() ? '[data-e2e="browse-like-icon"], [data-e2e="like-icon"]' : '[data-e2e="like-icon"]', root); return icon && (icon.closest('button') || icon); };
  const is_liked = (button) => {
    const told = button.getAttribute('aria-pressed');
    if (told) return told === 'true';
    const ink = one('svg path, svg', button);
    const c = ink && /rgba?\((\d+), (\d+), (\d+)/.exec(getComputedStyle(ink).fill === 'none' ? getComputedStyle(ink).color : getComputedStyle(ink).fill);
    return !!c && +c[1] > 200 && +c[2] < 100 && +c[3] < 140;
  };
  const link_name = (root) => {
    const link = root && root !== document ? one('[data-e2e="anchoring-description-layer"] a[href*="/@"], [data-e2e="anchoring-chrome-host"] a[href*="/@"]', root) || (root.matches(ITEM) ? one('a[href*="/@"]', root) : null) : null;
    const name = link && /\/@([^/?#]+)/.exec(link.getAttribute('href'));
    return name ? decodeURIComponent(name[1]) : '';
  };
  // L'habillage commun a un instant de retard sur la vidéo : est-ce bien le sien ?
  let before = '', since = 0;
  const looks = (root) => root ? ['like-count', 'comment-count', 'share-count', 'video-desc'].map((n) => words(root, n)).join('|') + link_name(root) : '';
  const dressed = (root, id) => {
    if (!root) return false;
    const post = one('[data-more-menu-item-id]', root);
    if (id && post) return post.getAttribute('data-more-menu-item-id') === id;
    const button = heart(root), file = button && file_of(button);
    if (id && file) return file.id === id;
    return Date.now() - since > 1500 || looks(root) !== before;
  };
  const address = (v) => typeof v === 'string' ? v : v && typeof v === 'object' ? address(v.urlList ? v.urlList[0] : v[0]) : '';
  const facts = () => {
    const card = now || photo_item();
    if (!card) return null;
    const id = number_of(card), file = file_of(card, id), root = dressing(), open = viewer(), ours = dressed(root, id || (file && file.id)), button = ours ? heart(root) : null;
    const f = { id: id || (file ? file.id : ''), who: '', what: '', face: '', love: null, talk: null, keep: null, send: null, liked: button ? is_liked(button) : !!(file && file.digged) };
    if (file) {
      const s = Object.assign({}, file.stats, file.statsV2), n = (v) => v === undefined || v === null || v === '' ? null : Number(v);
      f.who = file.author.uniqueId || ''; f.what = file.desc || ''; f.face = address(file.author.avatarThumb || file.author.avatarMedium || file.author.avatarLarger);
      f.talk = n(s.commentCount); f.keep = n(s.collectCount); f.send = n(s.shareCount); f.love = n(s.diggCount);
      if (f.love !== null) f.love = Math.max(0, f.love + (f.liked ? 1 : 0) - (file.digged ? 1 : 0));
    }
    if (ours) {
      const n = (...names) => { for (const name of names) { const v = number(words(root, name)); if (v !== null) return v; } return null; };
      f.who = f.who || (open ? words(root, 'browse-username', 'browser-nickname') : words(root, 'video-author-uniqueid', 'video-author-nickname')) || link_name(root);
      f.what = f.what || (open ? words(root, 'browse-video-desc') : words(root, 'video-desc') || (root !== document ? all('span[data-e2e^="desc-span"]', root).map((e) => e.textContent).join('').trim() : ''));
      if (!f.face) { const i = one('[data-e2e="video-author-avatar"] img, img[data-e2e="video-author-avatar"], [data-e2e="browse-user-avatar"] img', root); f.face = i ? i.currentSrc || i.src : ''; }
      if (f.love === null) f.love = open ? n('browse-like-count', 'like-count') : n('like-count');
      if (f.talk === null) f.talk = open ? n('browse-comment-count', 'comment-count') : n('comment-count');
      if (f.keep === null) f.keep = n('favorite-count', 'collect-count', 'undefined-count');
      if (f.send === null) f.send = n('share-count');
    }
    return f;
  };
  let drawn = '', faced = '';
  let liked = false;
  const infos = () => {
    if (!over_make()) return;
    const f = view === 'feed' ? facts() : null, key = JSON.stringify(f);
    if (key === drawn) return;
    drawn = key;
    liked = !!f && f.liked;
    at.who.textContent = f && f.who ? '@' + f.who.replace(/^@/, '') : '';
    at.what.textContent = f ? f.what : '';
    for (const name of ['love', 'talk', 'keep', 'send']) count[name].textContent = f ? french(f[name]) : '';
    count.love.parentElement.classList.toggle('on', liked);
    const face = f ? f.face : '';
    if (face !== faced) {  // jamais la photo d'un autre : l'ancienne part tout de suite, la nouvelle vient quand elle est là
      faced = face;
      at.face.textContent = '';
      if (face) { const i = picture(at.face, face); i.onerror = () => i.remove(); }
    }
    show('text', !!f && !!(f.who || f.what)); show('shade', !!f); show('side', !!f); show('line', !!now && !!f);
  };
  // À chaque changement de vidéo, plus rien de la précédente ne reste à l'écran.
  const forget = () => {
    before = looks(dressing());
    since = Date.now();
    drawn = '';
    liked = false;
    if (!over_make()) return;
    faced = '';
    at.face.textContent = at.who.textContent = at.what.textContent = '';
    for (const name of ['love', 'talk', 'keep', 'send']) count[name].textContent = '';
    count.love.parentElement.classList.remove('on');
    for (const name of ['text', 'shade', 'side', 'line']) show(name, false);
  };

  // ---- la montrer ------------------------------------------------------------
  const room = () => innerHeight - BAR / 540 * innerWidth;  // la hauteur au-dessus des onglets
  // Toujours à son format d'origine, et en entier. (Un film 9:16 est un rien plus large que l'écran : il le remplit, à 3 % près.)
  const fit = (v) => {
    if (!v.videoWidth || !v.videoHeight) return;
    const film = v.videoWidth / v.videoHeight, screen = innerWidth / room();
    const kept = Math.min(film, screen) / Math.max(film, screen);
    v.style.setProperty('--tt-fit', kept > 0.93 ? 'cover' : 'contain');
  };
  const sound = (v) => {
    if (v.muted !== set.muted) v.muted = set.muted;
    if (Math.abs(v.volume - set.volume) > 0.005) v.volume = set.volume;
  };
  const release = () => {
    if (!now) return;
    const v = now;
    now = null;
    try { v.hidePopover(); } catch (_) { /* déjà fermé */ }
    v.removeAttribute('popover');
    v.removeAttribute('data-tt-now');
    v.style.removeProperty('--tt-fit');
  };
  let last_number = '';
  const promote = (v) => {
    if (now !== v) {
      release();
      forget();
      now = v;
      revived = 0;
      v.setAttribute('data-tt-now', '');
      v.popover = 'manual';
    }
    const id = number_of(v);
    if (id !== last_number) { if (last_number) forget(); last_number = id; }  // le même lecteur, mais une autre vidéo
    fit(v);
    let up = false;
    try { up = v.matches(':popover-open'); if (!up) { v.showPopover(); } } catch (_) { /* le style fixe suffit */ }
    if (!up || !over || !over.isConnected) over_raise();
    if (set.open) { sound(v); if (!set.paused && v.paused) start(v); }
    show('photo', false);
    infos();
  };
  const start = (v) => { const p = v.play(); if (p) p.catch((e) => { if (String(e).includes('NotAllowed')) { v.muted = true; v.play().then(() => { v.muted = set.muted; }).catch(() => {}); } }); };
  const silence = () => all('video, audio').forEach((v) => v.pause());

  // ---- ce qui gêne -----------------------------------------------------------
  // Une vérification « es-tu un robot » : seulement si elle se voit vraiment, et que rien ne joue depuis un moment.
  let advanced = Date.now(), reached = -1;
  const captcha = () => {
    if (now && now.currentTime !== reached) { reached = now.currentTime; advanced = Date.now(); }
    if (set.paused) advanced = Date.now();
    if (Date.now() - advanced < 4000) return false;
    return all('[id*="captcha" i], [class*="captcha" i]').some((e) => {
      const r = e.getBoundingClientRect();
      return r.width > 150 && r.height > 120 && seen(e) > 0.5 && (!e.checkVisibility || e.checkVisibility({ opacityProperty: true, visibilityProperty: true, checkOpacity: true, checkVisibilityCSS: true }));
    });
  };
  const LOGIN_CLOSE = '[data-e2e="modal-close-inner-button"], #login-modal [aria-label="Close"], [data-e2e="login-modal"] [aria-label="Close"]';
  const clear_way = () => { const x = one(LOGIN_CLOSE); if (x) x.click(); return !!x; };

  // ---- le compte ---------------------------------------------------------------
  // Son pseudo s'il est connecté, null s'il ne l'est pas, undefined tant qu'on ne sait pas.
  let told;
  const account = () => {
    const link = one('a[data-e2e="nav-profile"][href*="/@"], [data-e2e="nav-profile"] a[href*="/@"]'), name = link && /\/@([^/?#]+)/.exec(link.getAttribute('href'));
    if (name && name[1] !== 'undefined') return decodeURIComponent(name[1]);
    if (told === undefined) {
      const raw = document.getElementById('__UNIVERSAL_DATA_FOR_REHYDRATION__');
      if (raw && document.readyState !== 'loading') {
        try { const context = JSON.parse(raw.textContent).__DEFAULT_SCOPE__['webapp.app-context']; told = context ? (context.user && context.user.uniqueId) || null : undefined; } catch (_) { /* ailleurs, alors */ }
      }
    }
    if (told) return told;
    if (kind() === 'login' || shown(one('[data-e2e="top-login-button"], [data-e2e="nav-login-button"], #header-login-button, #top-right-action-bar-login-button'))) return null;
    return told === null && performance.now() > 5000 ? null : undefined;
  };
  let known = '';
  const tell_account = () => { const me = account(), text = me ? `me ${me}` : me === null ? 'nobody' : known; if (text !== known) { known = text; say(text); } };

  // ---- changer de vidéo ------------------------------------------------------
  const usable = (e) => e && !e.disabled && e.getBoundingClientRect().width > 0 && getComputedStyle(e).visibility !== 'hidden';
  const scroller = (e) => {
    for (let p = e && e.parentElement; p; p = p.parentElement) if (p.scrollHeight > p.clientHeight + 40 && /auto|scroll/.test(getComputedStyle(p).overflowY)) return p;
    return (e ? e.ownerDocument : document).scrollingElement;
  };
  const place = () => {
    const items = cards();
    let best = -1, most = 0.3;
    items.forEach((e, i) => { const s = seen(extent(e)); if (s > most) { most = s; best = i; } });
    return { items, index: best };
  };
  const ways = [
    // la visionneuse (page d'une vidéo, d'un profil)
    (way) => { const b = one(way > 0 ? '[data-e2e="arrow-right"]' : '[data-e2e="arrow-left"]'); if (!usable(b)) return false; b.click(); return true; },
    // les boutons du fil
    (way) => { const b = one(way > 0 ? '[data-e2e="feed-navigation-next"]' : '[data-e2e="feed-navigation-prev"]'); if (!usable(b)) return false; b.click(); return true; },
    // la carte d'après
    (way, from) => {
      const { items, index } = place(), mine = from ? items.findIndex((e) => e.contains(from) && seen(extent(e)) > 0.3) : -1, to = items[(mine < 0 ? index : mine) + way];
      if (!to || (mine < 0 && index < 0)) return false;
      extent(to).scrollIntoView({ block: 'center', behavior: 'instant' });
      return true;
    },
    // la touche que TikTok écoute lui-même
    (way) => { say(way > 0 ? 'key ArrowDown' : 'key ArrowUp'); return !!host; },
    (way, from) => { const s = scroller(from); if (!s) return false; s.scrollBy({ top: way * s.clientHeight, behavior: 'instant' }); return true; },
  ];
  const mark = () => { const v = pick(), { items, index } = place(); return [v, v && v.currentSrc, index < 0 ? null : items[index]]; };
  const go = async (way) => {
    if (moving || !set.open) return;
    moving = true;
    const old = now;
    try {
      // La dernière image reste à l'écran et glisse, pour que rien d'autre ne se voie entre deux vidéos.
      forget();
      if (old && old.videoWidth) {
        const c = at.copy, full = old.style.getPropertyValue('--tt-fit') === 'cover';
        c.width = 540; c.height = Math.round(540 * room() / innerWidth);
        const scale = (full ? Math.max : Math.min)(c.width / old.videoWidth, c.height / old.videoHeight);
        const w = old.videoWidth * scale, h = old.videoHeight * scale, pen = c.getContext('2d');
        pen.fillStyle = '#000'; pen.fillRect(0, 0, c.width, c.height);
        try { pen.drawImage(old, (c.width - w) / 2, (c.height - h) / 2, w, h); } catch (_) { /* rien à copier */ }
        c.getAnimations().forEach((a) => a.cancel());
        show('copy', true);
      } else cover(true);
      if (old) old.pause();
      release();
      const was = mark();
      let changed = false;
      for (const go_one of ways) {
        if (!set.open) break;
        clear_way();
        if (!go_one(way, old)) continue;
        for (let t = 0; t < 18 && !changed; ++t) {
          await wait(60);
          const after = mark();
          changed = after[2] !== was[2] || (after[0] && (after[0] !== was[0] || after[1] !== was[1]));
        }
        if (changed) break;
      }
      set.paused = false;
      if (!changed) {
        if (set.open) toast(way > 0 ? 'Pas de vidéo suivante' : 'Première vidéo');
        if (old && old.isConnected) promote(old);
      } else {
        // On attend qu'elle ait une image avant de la montrer.
        let next = null;
        for (let t = 0; t < 60; ++t) { next = pick(); if (next && next !== old && next.readyState > 1) break; if (next && next === old && old.currentSrc !== was[1]) break; if (!next && pick_photo()) break; await wait(50); }
        if (next) promote(next);
      }
      const c = at.copy;
      if (!c.classList.contains('hide')) {
        c.animate([{ transform: 'none' }, { transform: `translateY(${changed ? -way * 100 : 0}%)` }], { duration: changed ? 220 : 1, easing: 'ease-out', fill: 'forwards' }).finished
          .catch(() => {}).then(() => { show('copy', false); c.getAnimations().forEach((a) => a.cancel()); });
      }
      say(changed ? 'moved' : 'stuck');
    } finally {
      moving = false;
      tick();
    }
  };

  // ---- messages, en lecture seule --------------------------------------------------
  // La liste et la conversation sont relues dans la page de TikTok et redessinées ici : ni champ de texte, ni bouton d'envoi, ni réaction.
  // Une conversation ne s'ouvre que si le joueur la choisit.
  const mail = { rows: [], pick: 0, chat: null, text: '', from: 0, tried: 0, name: '', was: '' };
  // (Un compte professionnel a sa messagerie dans un cadre, sur la même adresse.)
  const desk = () => { const f = one('iframe[src*="messages"]'); try { if (f && f.contentDocument && f.contentDocument.body) return f.contentDocument; } catch (_) { /* pas à nous */ } return document; };
  const ROW = '[data-e2e="dm-new-conversation-item"], [data-e2e="chat-list-item"]';
  const DAY = 'lundi|mardi|mercredi|jeudi|vendredi|samedi|dimanche|lun|mar|mer|jeu|ven|sam|dim|monday|tuesday|wednesday|thursday|friday|saturday|sunday|mon|tue|wed|thu|fri|sat|sun';
  const MONTH = 'janvier|janv|f[eé]vrier|f[eé]vr?|mars|avril|avr|mai|juin|juillet|juil|ao[uû]t|septembre|sept|octobre|oct|novembre|nov|d[eé]cembre|d[eé]c|january|jan|february|feb|march|mar|april|apr|may|june|jun|july|jul|august|aug|september|sep|october|november|december';
  const TIME = new RegExp(`^(\\d{1,2}[:h]\\d{2}( ?[ap]\\.?m\\.?)?|\\d{1,2}[/.-]\\d{1,2}([/.-]\\d{2,4})?|\\d{4}[/.-]\\d{1,2}[/.-]\\d{1,2}|\\d+ ?(s|sec|min|m|h|j|d|w|sem|mo|mois|an|ans|y)\\.?( ago)?|il y a .{1,14}|hier|yesterday|aujourd.hui|today|(just )?now|maintenant|(${DAY})\\.?( \\d{1,2}[:h]\\d{2})?|\\d{1,2} (${MONTH})\\.?( \\d{4})?|(${MONTH})\\.? \\d{1,2}(, \\d{4})?)$`, 'i');
  // Les mots d'un élément, morceau par morceau, dans l'ordre. (Un émoticône dessiné compte pour son nom.)
  const pieces = (e) => {
    const out = [];
    const read = (n) => {
      if (n.nodeType === 3) { const t = n.nodeValue.trim(); if (t) out.push([t, n.parentElement]); }
      else if (n.nodeType === 1 && !/^(STYLE|SCRIPT|SVG)$/i.test(n.tagName)) {
        if (n.tagName === 'IMG') { if (n.alt && n.getBoundingClientRect().height < 34 && !n.closest('[class*="avatar" i]')) out.push([n.alt, n]); }
        else n.childNodes.forEach(read);
      }
    };
    read(e);
    return out;
  };
  const source = (i) => i ? i.currentSrc || i.src || '' : '';
  const read_rows = () => all(ROW, desk()).map((e) => {
    const named = one('[data-e2e="dm-new-conversation-nickname"], [class*="InfoNickname"]', e), parts = pieces(e), name = named ? named.textContent.trim() : parts.length ? parts[0][0] : '';
    const rest = parts.filter(([, p]) => named ? !named.contains(p) : p !== parts[0][1]).map(([t]) => t).filter((t) => !/^[·•|]$/.test(t));
    const badge = one('[data-e2e*="unread" i], [class*="unread" i], [class*="BadgeCount"], [class*="RedDot"]', e);
    let time = '', unread = badge && shown(badge) ? number(badge.textContent) || true : 0;
    for (let i = rest.length; i-- > 0;) {
      const t = rest[i].replace(/^[·•]\s*/, '');
      if (!time && TIME.test(t)) { time = t; rest.splice(i, 1); }
      else if (/^\d{1,3}\+?$/.test(t) && (unread || i === rest.length - 1)) { unread = parseInt(t, 10) || unread; rest.splice(i, 1); }
    }
    return { id: e.getAttribute('data-conv-id') || '', name, last: rest.join(' '), time, unread, face: source(all('img', e).find((i) => i.getBoundingClientRect().width >= 20)) };
  });
  const same_row = (a, b) => a.id ? a.id === b.id : a.name === b.name;
  // TikTok peut ne garder dans la page que ce qui est à l'écran : ce qu'on a déjà lu reste dans la liste.
  const gather = () => {
    const here = read_rows();
    if (!here.length) return;
    const chosen = mail.rows[mail.pick], list = scroller(one(ROW, desk())), first = !list || list.scrollTop < 5;
    const old = mail.rows.filter((r) => !here.some((n) => same_row(n, r)));
    if (first) mail.rows = [...here, ...old];
    else { for (const n of here) { const i = mail.rows.findIndex((r) => same_row(r, n)); if (i < 0) mail.rows.push(n); else mail.rows[i] = n; } }
    mail.pick = chosen ? Math.max(0, mail.rows.findIndex((r) => same_row(r, chosen))) : 0;
  };
  const element_of = (row) => all(ROW, desk())[read_rows().findIndex((r) => same_row(r, row))] || null;
  // La ligne d'une conversation, en faisant défiler la liste de TikTok jusqu'à elle s'il ne la garde pas dans la page.
  const reach = async (row) => {
    for (let n = 0; n < 60; ++n) {
      const e = element_of(row), here = e ? null : read_rows(), list = here && here.length ? scroller(one(ROW, desk())) : null;
      if (e || !list) return e;
      const first = mail.rows.findIndex((r) => same_row(r, here[0])), up = mail.rows.indexOf(row) < first, was = list.scrollTop;
      list.scrollTop += (up ? -0.8 : 0.8) * list.clientHeight;
      await wait(70);
      if (list.scrollTop === was) return element_of(row);
    }
    return null;
  };
  const press = (e) => {
    const r = e.getBoundingClientRect(), o = { bubbles: true, cancelable: true, composed: true, view: e.ownerDocument.defaultView, clientX: r.left + r.width / 2, clientY: r.top + r.height / 2, button: 0, pointerId: 1, isPrimary: true, pointerType: 'mouse' };
    for (const [type, C] of [['pointerdown', PointerEvent], ['mousedown', MouseEvent], ['pointerup', PointerEvent], ['mouseup', MouseEvent], ['click', MouseEvent]]) e.dispatchEvent(new C(type, o));
  };
  const chat_name = () => { const d = desk(), box = one('[data-e2e="dm-new-chatbox"]', d) || d; return words(box, 'dm-new-chat-nickname', 'chat-nickname', 'chat-uniqueid'); };
  const read_chat = () => {
    const d = desk(), box = one('[data-e2e="dm-new-message-list"]', d) || one('[data-e2e="dm-new-chatbox"]', d) || d, b = box.getBoundingClientRect(), out = [];
    for (const e of all('[data-e2e="dm-new-chat-item"], [data-e2e="chat-item"]', box)) {
      const body = one('[data-e2e="dm-new-message-text"]', e), parts = pieces(body || e).map(([t]) => t);
      const images = all('img', e).filter((i) => { const r = i.getBoundingClientRect(); return r.width >= 56 && r.height >= 56 && !i.closest('[class*="avatar" i], [data-e2e*="avatar" i]'); }).map(source).filter(Boolean).slice(0, 4);
      if (!parts.length && !images.length) continue;
      const ref = body || all('img', e).find((i) => images.includes(source(i))) || (pieces(e)[0] || [])[1] || e, r = ref.getBoundingClientRect(), left = r.left - b.left, right = b.right - r.right;
      out.push({ text: body ? body.innerText.trim() || parts.join(' ') : parts.join('\n'), images, side: !body && !images.length && Math.abs(left - right) < b.width * 0.12 ? 'mid' : right < left - 8 ? 'mine' : '' });
    }
    return out;
  };
  const draw_rows = () => {
    const text = JSON.stringify([mail.rows, mail.pick]);
    if (text === mail.text) return;
    mail.text = text;
    at.head.textContent = '';
    make('span', at.head, 'Messages');
    at.body.className = '';
    at.body.textContent = '';
    mail.rows.forEach((r, i) => {
      const row = make('div', at.body, undefined, `row${i === mail.pick ? ' pick' : ''}${r.unread ? ' new' : ''}`), p = (picture(row, r.face), make('p', row));
      make('b', p, r.name); make('span', p, r.last);
      const side = make('em', row, r.time);
      if (r.unread) make('i', side, r.unread === true ? '' : String(r.unread));
    });
    const chosen = at.body.children[mail.pick];
    if (chosen) at.body.scrollTop = Math.max(0, chosen.offsetTop - at.body.offsetTop - at.body.clientHeight / 2 + 49);
  };
  const draw_chat = (said) => {
    const text = JSON.stringify([mail.chat.name, said]);
    if (text === mail.text) return;
    const fresh = !mail.text.startsWith('['), low = fresh || at.body.scrollTop + at.body.clientHeight > at.body.scrollHeight - 60, tall = at.body.scrollHeight, up = at.body.scrollTop;
    mail.text = text;
    at.head.textContent = '';
    if (mail.chat.face) picture(at.head, mail.chat.face);
    make('span', at.head, mail.chat.name);
    at.body.className = '';
    at.body.textContent = '';
    for (const s of said) {
      const p = make('p', make('div', at.body, undefined, `said ${s.side}`), s.text);
      for (const i of s.images) picture(p, i);
    }
    at.body.scrollTop = low ? at.body.scrollHeight : up + at.body.scrollHeight - tall;
  };
  const messages_tick = () => {
    if (view !== 'chat') {
      gather();
      if (mail.rows.length) { view = 'inbox'; lost = 0; cover(false); show('list', true); draw_rows(); return; }
      lost = lost || Date.now();
      const there = one('[data-e2e="dm-new-conversation-list"]', desk());
      if (Date.now() - lost < (there ? 5000 : 12000)) { view = 'wait'; cover(true); return; }
      if (there) { view = 'empty'; cover(false); show('list', true); at.head.textContent = ''; make('span', at.head, 'Messages'); at.body.textContent = ''; make('div', at.body, 'Aucune conversation', 'empty'); mail.text = ''; } else note('messages');
      return;
    }
    const open = mail.text.startsWith('['), waited = mail.from ? Date.now() - mail.from : 0;
    if (!open) {
      // La conversation demandée est-elle là ? Tant que ce n'est pas elle, avec ses messages à elle, on n'en montre aucune autre.
      const name = chat_name(), right = same_name(name, mail.chat.name), said = !mail.from ? [] : right || (name && name !== mail.name) ? read_chat() : [];
      if (said.length && (mail.was !== JSON.stringify(said) || (right && (same_name(mail.name, mail.chat.name) || waited > 4000)))) { cover(false); show('list', true); draw_chat(said); return; }
      if (waited > 900 && mail.tried === 0) { mail.tried = 1; const e = element_of(mail.chat); if (e && !right) press(one('[data-e2e="dm-new-conversation-nickname"]', e) || e); }
      if (right && waited > 5000) { cover(false); show('list', true); at.head.textContent = ''; make('span', at.head, mail.chat.name); at.body.className = at.body.textContent = ''; make('div', at.body, 'Aucun message à montrer', 'empty'); return; }
      if (waited > 9000) { toast('TikTok n\u2019ouvre pas\ncette conversation', 2200); leave_chat(); } else cover(true);
      return;
    }
    const said = read_chat();
    if (said.length) { cover(false); show('list', true); draw_chat(said); }
  };
  const plain = (name) => name.toLowerCase().replace(/[^\p{L}\p{N}]/gu, '');
  const same_name = (a, b) => { const x = plain(a || ''), y = plain(b || ''); return a === b || (x.length > 0 && (x === y || (x.length > 5 && y.length > 5 && (x.startsWith(y) || y.startsWith(x))))); };
  const open_chat = async () => {
    const row = mail.rows[mail.pick];
    if (!row) return;
    view = 'chat';
    mail.chat = row; mail.text = ''; mail.from = 0; mail.tried = 0; mail.name = chat_name(); mail.was = JSON.stringify(read_chat());
    cover(true);
    const e = await reach(row);
    if (view !== 'chat' || mail.chat !== row) return;
    mail.from = Date.now();
    if (e) e.click(); else { toast('Conversation introuvable', 2000); leave_chat(); }
  };
  const leave_chat = () => { view = 'inbox'; mail.chat = null; mail.text = ''; draw_rows(); cover(false); show('list', true); };
  const browse_mail = (way) => {
    if (view === 'chat') {
      const step = 260, up = at.body.scrollTop;
      at.body.scrollTo({ top: up + way * step, behavior: 'smooth' });
      if (way < 0 && up < step) { const first = one('[data-e2e="dm-new-chat-item"], [data-e2e="chat-item"]', desk()); if (first) first.scrollIntoView({ block: 'start' }); }  // TikTok charge les plus anciens
      return;
    }
    if (!mail.rows.length) return;
    mail.pick = Math.min(mail.rows.length - 1, Math.max(0, mail.pick + way));
    draw_rows();
    const rows = all(ROW, desk());
    if (way > 0 && mail.pick >= mail.rows.length - 4 && rows.length) rows[rows.length - 1].scrollIntoView({ block: 'end' });  // la suite de la liste
    if (way < 0 && mail.pick < 3 && rows.length) scroller(rows[0]).scrollTop = 0;
  };

  // ---- mon profil --------------------------------------------------------------------
  let profile_text = '';
  const profile_tick = () => {
    const name = words(document, 'user-title'), posts = all('[data-e2e="user-post-item"]');
    if (!name) {
      lost = lost || Date.now();
      if (Date.now() - lost < 12000) { view = 'wait'; cover(true); } else note('profile');
      return;
    }
    lost = 0;
    view = 'profile';
    const me = {
      name: words(document, 'user-subtitle') || name, id: name.replace(/^@/, ''), bio: (one('[data-e2e="user-bio"]') || { innerText: '' }).innerText.trim(), face: source(one('[data-e2e="user-avatar"] img, img[data-e2e="user-avatar"]')),
      counts: [['following-count', 'Suivis'], ['followers-count', 'Followers'], ['likes-count', 'J\u2019aime']].map(([k, l]) => [french(number(words(document, k))), l]),
      posts: posts.map((e) => ({ cover: source(all('img', e).find((i) => i.getBoundingClientRect().width > 60) || one('img', e)), seen: french(number(words(e, 'video-views'))) })),
    };
    cover(false);
    show('list', true);
    const text = JSON.stringify(me);
    if (text === profile_text) return;
    profile_text = text;
    const up = at.body.scrollTop;
    at.head.textContent = '';
    at.body.className = 'full';
    at.body.textContent = '';
    const top = make('div', at.body);
    top.id = 'me';
    picture(top, me.face);
    make('b', top, me.name); make('small', top, '@' + me.id);
    const line = make('ul', top);
    for (const [n, l] of me.counts) { const li = make('li', line); make('strong', li, n || '\u2013'); li.append(l); }
    if (me.bio) make('p', top, me.bio);
    if (me.posts.length) {
      const grid = make('div', at.body);
      grid.id = 'grid';
      for (const p of me.posts) { const d = make('div', grid); if (p.cover) picture(d, p.cover); if (p.seen) make('span', d, '\u25b7 ' + p.seen); }
    } else make('div', at.body, 'Aucune publication à montrer', 'empty');
    at.body.scrollTop = up;
  };
  const browse_profile = (way) => {
    at.body.scrollTo({ top: at.body.scrollTop + way * 241, behavior: 'smooth' });
    const posts = all('[data-e2e="user-post-item"]');
    if (way > 0 && posts.length && at.body.scrollTop + at.body.clientHeight > at.body.scrollHeight - 700) posts[posts.length - 1].scrollIntoView({ block: 'end' });
  };

  // ---- surveillance ----------------------------------------------------------
  // Ce que TikTok.asi doit savoir pour l'aide affichée dans le jeu : la vue, et l'état des boutons. Jamais de contenu.
  let reported = '';
  const report = () => {
    const text = `state ${view} ${set.paused ? 1 : 0} ${set.muted ? 1 : 0} ${liked ? 1 : 0}`;
    tell_account();
    if (text !== reported) { reported = text; say(text); }
  };
  const feed_tick = () => {
    view = 'feed';
    show('list', false);
    if (captcha()) {
      view = 'check';
      release();
      forget();
      cover(false); show('photo', false);
      toast('TikTok demande une vérification.\nAppuie sur F11 pour ouvrir la fenêtre.', 2500);
      return;
    }
    clear_way();
    const v = pick(), photo = v ? null : pick_photo();
    if (v) {
      lost = 0;
      promote(v);
      if (v.readyState > 1) cover(false);
      return;
    }
    if (photo) {
      lost = 0;
      release();
      if (at.photo.src !== photo.currentSrc) { at.photo.src = photo.currentSrc; forget(); }
      show('photo', true); cover(false); infos();
      return;
    }
    if (now && !now.isConnected) { release(); forget(); }
    // Rien à montrer (page de connexion, profil, erreur) : un mot d'explication, ou la page elle-même, au bout d'un moment.
    const first = set.tab <= HOME && kind() === 'profile' && one('[data-e2e="user-post-item"] a[href*="/video/"], [data-e2e="user-post-item"] a[href*="/photo/"]');
    lost = lost || Date.now();
    if (first && Date.now() - lost > 600) { lost = Date.now(); first.click(); }
    else if (Date.now() - lost > 9000 && document.readyState === 'complete') {
      if (set.tab === FRIENDS) note('friends');
      else { cover(false); toast('F11 : ouvrir TikTok dans une fenêtre', 1500); }
    } else cover(true);
  };
  function tick() {
    if (!over_make()) return;
    if (at.wide !== innerWidth) size();
    if (!set.open) { if (!over.matches(':popover-open')) over_raise(); return; }
    if (moving) return;
    if (!over.matches(':popover-open')) over_raise();
    const k = kind();
    if (k === 'login' || (set.tab > HOME && account() === null)) { silence(); release(); show('list', false); note('login'); }
    else if (set.tab === MESSAGES) { silence(); messages_tick(); }
    else if (set.tab === PROFILE) { silence(); profile_tick(); }
    else feed_tick();
    report();
  }
  setInterval(tick, 300);
  setInterval(() => {
    if (now && now.duration > 0 && at.done) at.done.style.width = (100 * now.currentTime / now.duration).toFixed(2) + '%';
    if (now && set.open && view === 'feed') { infos(); if (now.paused && !set.paused && !moving && revived < 5) { ++revived; start(now); } else if (!now.paused) revived = 0; }
    tell_account();
    if (set.shown) say(`beat ${now && !now.paused && now.readyState > 2 ? 1 : 0}`);
  }, 1000);

  // (Les événements d'une vidéo ne remontent pas, mais ils descendent.) Rien ne joue si TikTok est fermé, ou hors d'un fil de vidéos.
  document.addEventListener('play', (e) => { if ((!set.open || set.tab > FRIENDS) && e.target.pause) e.target.pause(); }, true);
  document.addEventListener('volumechange', (e) => { if (set.open && e.target === now) sound(now); }, true);
  document.addEventListener('loadedmetadata', (e) => { if (e.target === now) fit(now); }, true);
  document.addEventListener('playing', () => { if (set.open && !moving && set.tab <= FRIENDS) tick(); }, true);

  // ---- commandes de TikTok.asi ------------------------------------------------
  let liking = false;
  const feed = () => view === 'feed';
  const commands = {
    // Cette page passe devant. `keep` : elle reprend là où elle en était, en pause ou non.
    open(o) {
      Object.assign(set, { open: true, shown: true, tab: o.tab === undefined ? HOME : o.tab, volume: o.volume, muted: !!o.muted }, o.keep ? {} : { paused: false });
      lost = 0; reported = '';
      if (!o.keep) { mail.chat = null; mail.text = ''; }
      view = 'wait';
      over_make(); over_raise(); light_tab();
      if (!now) cover(true);
      if (now && set.tab <= FRIENDS) { sound(now); if (!set.paused) start(now); }
      tick();
      report();
    },
    // `home` : c'est l'accueil, et c'est lui qu'on verra d'abord la prochaine fois.
    close(o) {
      set.open = set.shown = false;
      show('say', false);
      silence();
      if (o.home) { set.tab = HOME; light_tab(); show('list', false); cover(!now); }
    },
    // Une autre page prend la suite : celle-ci se tait et garde l'écran le temps que l'autre arrive, avec l'onglet demandé allumé.
    wait(o) {
      set.open = false; set.shown = true; set.tab = o.tab;
      silence();
      over_make(); over_raise(); light_tab(); show('say', false); show('list', false);
      if (o.note) note(o.note); else { view = 'wait'; cover(true); }
    },
    next() { if (feed()) go(1); else if (set.tab === MESSAGES) browse_mail(1); else if (view === 'profile') browse_profile(1); },
    previous() { if (feed()) go(-1); else if (set.tab === MESSAGES) browse_mail(-1); else if (view === 'profile') browse_profile(-1); },
    pause() {
      if (view === 'inbox') { open_chat(); return; }
      if (!feed()) return;
      set.paused = !set.paused;
      if (now) { if (set.paused) now.pause(); else start(now); }
      toast(set.paused ? '\u275a\u275a' : '\u25b6', set.paused ? 900 : 500);
    },
    back() { if (view === 'chat') leave_chat(); },
    mute(o) { set.muted = !!o; if (now) sound(now); if (feed()) toast(set.muted ? 'Son coupé' : 'Son remis'); },
    volume(o) { set.volume = o; set.muted = false; if (now) sound(now); if (feed()) toast(`Volume ${Math.round(o * 100)}\u00a0%`); },
    // Un appui, un seul clic sur le bouton de TikTok : c'est lui qui aime ou retire, et c'est son état qui s'affiche ensuite.
    async like() {
      if (liking || !feed()) return;
      liking = true;
      try {
        const id = () => now ? number_of(now) || (file_of(now) || {}).id : '';
        for (let t = 0; t < 40 && (moving || !dressed(dressing(), id())); ++t) await wait(50);
        const b = set.open && heart(dressing());
        if (!b) { if (set.open) toast('J\u2019aime indisponible ici'); return; }
        b.click();
        const e = count.love.parentElement;
        e.classList.remove('pop'); void e.offsetWidth; e.classList.add('pop');
        for (const ms of [120, 380, 500]) { await wait(ms); if (clear_way()) toast('Connecte-toi d\u2019abord à TikTok', 2200); infos(); report(); }
      } finally { liking = false; }
    },
  };
  Object.defineProperty(window, '__tt', { value: (name, value) => { try { const r = commands[name](value === undefined || value === null ? {} : value); if (r && r.catch) r.catch(() => say(`error ${name}`)); if (set.open && name !== 'open') report(); } catch (e) { say(`error ${name} ${e && e.name}`); } } });
  over_make();
  say('ready ' + kind());
})();
