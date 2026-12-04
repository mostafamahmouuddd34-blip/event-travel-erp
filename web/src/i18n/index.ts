import i18n from "i18next";
import { initReactI18next } from "react-i18next";
import en from "./en.json";
import ar from "./ar.json";
import type { Locale } from "../api/types";

const STORAGE_KEY = "erp.lang";

function initialLanguage(): Locale {
  try {
    const saved = localStorage.getItem(STORAGE_KEY);
    if (saved === "en" || saved === "ar") return saved;
  } catch {
    /* ignore */
  }
  return navigator.language?.toLowerCase().startsWith("ar") ? "ar" : "en";
}

// Arabic flips the whole layout to right-to-left through the <html dir> attribute; the CSS
// uses logical properties (margin-inline-start, etc.) so nothing else has to change.
function applyDocumentLanguage(lng: string) {
  const lang = lng === "ar" ? "ar" : "en";
  document.documentElement.lang = lang;
  document.documentElement.dir = lang === "ar" ? "rtl" : "ltr";
}

void i18n.use(initReactI18next).init({
  resources: { en: { translation: en }, ar: { translation: ar } },
  lng: initialLanguage(),
  fallbackLng: "en",
  interpolation: { escapeValue: false },
  returnNull: false,
});

applyDocumentLanguage(i18n.language);
i18n.on("languageChanged", applyDocumentLanguage);

export function setLanguage(lng: Locale) {
  try {
    localStorage.setItem(STORAGE_KEY, lng);
  } catch {
    /* ignore */
  }
  if (i18n.language !== lng) void i18n.changeLanguage(lng);
}

export function currentLanguage(): Locale {
  return i18n.language === "ar" ? "ar" : "en";
}

export default i18n;
