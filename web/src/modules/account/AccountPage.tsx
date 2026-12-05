import { useState, type FormEvent } from "react";
import { useTranslation } from "react-i18next";
import { authApi } from "../../api/endpoints";
import type { Locale } from "../../api/types";
import { useAuth } from "../../auth/AuthProvider";
import { Card, ErrorMessage, Field, Notice, PageHeader } from "../../components/ui";
import { setLanguage } from "../../i18n";

export function AccountPage() {
  const { t } = useTranslation();
  const { me, refresh } = useAuth();

  const [fullName, setFullName] = useState(me?.full_name ?? "");
  const [locale, setLocale] = useState<Locale>(me?.locale ?? "en");
  const [profileError, setProfileError] = useState<unknown>(null);
  const [profileSaved, setProfileSaved] = useState(false);
  const [savingProfile, setSavingProfile] = useState(false);

  const [current, setCurrent] = useState("");
  const [next, setNext] = useState("");
  const [confirm, setConfirm] = useState("");
  const [passwordError, setPasswordError] = useState<unknown>(null);
  const [passwordMessage, setPasswordMessage] = useState<string | null>(null);
  const [mismatch, setMismatch] = useState(false);
  const [savingPassword, setSavingPassword] = useState(false);

  async function saveProfile(event: FormEvent) {
    event.preventDefault();
    setSavingProfile(true);
    setProfileError(null);
    setProfileSaved(false);
    try {
      const saved = await authApi.updateMe({ full_name: fullName.trim(), locale });
      setLanguage(saved.locale);
      await refresh();
      setProfileSaved(true);
    } catch (e) {
      setProfileError(e);
    } finally {
      setSavingProfile(false);
    }
  }

  async function changePassword(event: FormEvent) {
    event.preventDefault();
    setPasswordError(null);
    setPasswordMessage(null);
    if (next !== confirm) {
      setMismatch(true);
      return;
    }
    setMismatch(false);
    setSavingPassword(true);
    try {
      await authApi.changePassword(current, next);
      setCurrent("");
      setNext("");
      setConfirm("");
      setPasswordMessage(t("account.password_changed"));
      if (me?.must_change_password) await refresh();
    } catch (e) {
      setPasswordError(e);
    } finally {
      setSavingPassword(false);
    }
  }

  return (
    <div>
      <PageHeader title={t("account.title")} />
      {me?.must_change_password && (
        <div className="alert alert-warn" role="alert" data-testid="must-change-password">
          {t("account.must_change_password")}
        </div>
      )}
      <div className="grid grid-2">
        <Card title={t("account.profile")}>
          <form className="form" onSubmit={saveProfile}>
            <ErrorMessage error={profileError} />
            {profileSaved && <Notice>{t("account.profile_saved")}</Notice>}
            <Field label={t("account.email")}>
              {(id) => <input id={id} value={me?.email ?? ""} disabled dir="ltr" />}
            </Field>
            {me?.username && (
              <Field label={t("users.username")}>
                {(id) => <input id={id} value={me.username ?? ""} disabled dir="ltr" />}
              </Field>
            )}
            {me?.job_title && (
              <Field label={t("users.job_title")}>
                {(id) => <input id={id} value={me.job_title ?? ""} disabled />}
              </Field>
            )}
            <Field label={t("account.full_name")}>
              {(id) => <input id={id} required value={fullName} onChange={(e) => setFullName(e.target.value)} />}
            </Field>
            <Field label={t("account.language")}>
              {(id) => (
                <select id={id} value={locale} onChange={(e) => setLocale(e.target.value as Locale)}>
                  <option value="en">English</option>
                  <option value="ar">العربية</option>
                </select>
              )}
            </Field>
            <div className="form-actions">
              <button type="submit" className="button button-primary" disabled={savingProfile}>
                {savingProfile ? t("common.saving") : t("common.save")}
              </button>
            </div>
          </form>
        </Card>

        <Card title={t("account.password")}>
          <form className="form" onSubmit={changePassword}>
            <ErrorMessage error={passwordError} />
            {mismatch && (
              <p className="alert alert-error" role="alert">
                {t("account.mismatch")}
              </p>
            )}
            {passwordMessage && <Notice>{passwordMessage}</Notice>}
            <Field label={t("account.current_password")}>
              {(id) => (
                <input id={id} type="password" autoComplete="current-password" required value={current} onChange={(e) => setCurrent(e.target.value)} />
              )}
            </Field>
            <Field label={t("account.new_password")} hint={t("users.password_hint")}>
              {(id, hintId) => (
                <input
                  id={id}
                  type="password"
                  autoComplete="new-password"
                  required
                  minLength={12}
                  aria-describedby={hintId}
                  value={next}
                  onChange={(e) => setNext(e.target.value)}
                />
              )}
            </Field>
            <Field label={t("account.confirm_password")}>
              {(id) => (
                <input id={id} type="password" autoComplete="new-password" required value={confirm} onChange={(e) => setConfirm(e.target.value)} />
              )}
            </Field>
            <div className="form-actions">
              <button type="submit" className="button button-primary" disabled={savingPassword}>
                {t("account.change")}
              </button>
            </div>
          </form>
        </Card>
      </div>
    </div>
  );
}
