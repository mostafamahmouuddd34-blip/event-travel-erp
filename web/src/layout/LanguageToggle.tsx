import { useTranslation } from "react-i18next";
import { useQueryClient } from "@tanstack/react-query";
import { authApi } from "../api/endpoints";
import { setLanguage } from "../i18n";
import { useAuth } from "../auth/AuthProvider";

// Switches between English and Arabic. When signed in, the choice is saved to the user's
// profile so it follows them to any device.
export function LanguageToggle() {
  const { t, i18n } = useTranslation();
  const { me } = useAuth();
  const queryClient = useQueryClient();
  const next = i18n.language === "ar" ? "en" : "ar";

  async function toggle() {
    setLanguage(next);
    if (me) {
      try {
        await authApi.updateMe({ locale: next });
        await queryClient.invalidateQueries({ queryKey: ["me"] });
      } catch {
        /* the interface already switched; saving the preference can be retried later */
      }
    }
  }

  return (
    <button
      type="button"
      className="button button-ghost"
      onClick={() => void toggle()}
      lang={next}
      data-testid="language-toggle"
    >
      {t("common.switch_language")}
    </button>
  );
}
