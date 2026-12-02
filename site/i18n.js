import {copy, messages} from './translations.js?v=20261202grid1';

const preferenceKey = 'chiptrack-site-language';
let savedLanguage;
try { savedLanguage = localStorage.getItem(preferenceKey); } catch {}
const requestedLanguage = new URL(location.href).searchParams.get('lang');
let language = ['en', 'ru'].includes(requestedLanguage) ? requestedLanguage
  : savedLanguage === 'ru' ? 'ru' : 'en';

export const getLanguage = () => language;
export function t(source, values = {}) {
  const translated = language === 'ru' ? messages[source] || source : source;
  return translated.replace(/\{(\w+)\}/g, (match, name) => values[name] ?? match);
}

const bindings = new Map();
export function setMessage(element, source, values = {}) {
  element.removeAttribute('data-i18n');
  bindings.set(element, {source, values});
  element.textContent = t(source, values);
}

export function translateAttributes(root = document) {
  for (const attribute of ['aria-label', 'title']) {
    root.querySelectorAll(`[data-i18n-${attribute}]`).forEach(element => {
      const values = JSON.parse(element.getAttribute('data-i18n-values') || '{}');
      element.setAttribute(attribute, t(element.getAttribute(`data-i18n-${attribute}`), values));
    });
  }
}

function applyLanguage() {
  document.documentElement.lang = language;
  document.querySelectorAll('[data-i18n]').forEach(element => {
    const entry = copy[element.dataset.i18n];
    if (entry) element.innerHTML = entry[language];
  });
  translateAttributes();
  for (const [element, {source, values}] of bindings) {
    if (element.isConnected) element.textContent = t(source, values);
  }
  document.querySelectorAll('[data-language]').forEach(button => {
    button.setAttribute('aria-pressed', String(button.dataset.language === language));
  });
  const title = document.querySelector('title');
  if (!title.dataset.originalTitle) title.dataset.originalTitle = title.textContent;
  const titles = {
    'CHIPTRACK | User guides': 'CHIPTRACK | Руководства',
    'CHIPTRACK | Credits': 'CHIPTRACK | Авторы и источники',
    'CHIPTRACK | Play in browser': 'CHIPTRACK | Играть в браузере',
    'Install CHIPTRACK 1.0': 'Установка CHIPTRACK 1.0',
  };
  title.textContent = language === 'ru' ? titles[title.dataset.originalTitle] || title.dataset.originalTitle : title.dataset.originalTitle;
  const description = document.querySelector('meta[name="description"]');
  if (description) {
    if (!description.dataset.originalContent) description.dataset.originalContent = description.content;
    description.content = language === 'ru'
      ? 'CHIPTRACK от Serëja. Пятидорожечный чиптюн-трекер для M-VAVE FM-1. Играй в браузере, устанавливай прошивку и скачивай руководства.'
      : description.dataset.originalContent;
  }
}

export function setLanguage(next) {
  if (!['en', 'ru'].includes(next)) return;
  language = next;
  try { localStorage.setItem(preferenceKey, language); } catch {}
  // Keep an explicit shareable language in the URL; the initial default is English.
  const url = new URL(location.href);
  url.searchParams.set('lang', language);
  history.replaceState(null, '', url);
  applyLanguage();
  document.dispatchEvent(new CustomEvent('chiptrack:language', {detail: language}));
}

document.querySelectorAll('[data-language]').forEach(button => {
  button.addEventListener('click', () => setLanguage(button.dataset.language));
});
// Preserve the selected language across page links even if storage is disabled.
document.addEventListener('click', event => {
  const link = event.target.closest('a[href]');
  if (!link || link.hasAttribute('download') || link.getAttribute('href').startsWith('#')) return;
  const url = new URL(link.href);
  const siteRoot = new URL('.', import.meta.url);
  if (url.origin === siteRoot.origin && url.pathname.startsWith(siteRoot.pathname)
      && (/\/$/.test(url.pathname) || /\.html$/.test(url.pathname))) {
    url.searchParams.set('lang', language);
    if (new URL(location.href).searchParams.get('view') === 'hub') url.searchParams.set('view', 'hub');
    link.href = url.href;
  }
});
applyLanguage();
