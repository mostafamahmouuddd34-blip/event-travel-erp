import { useState, type FormEvent } from "react";
import { useMutation, useQuery, useQueryClient } from "@tanstack/react-query";
import { useTranslation } from "react-i18next";
import { activitiesApi, type Activity, type ActivityKind, type EntityType } from "../../api/sales";
import { useAuth } from "../../auth/AuthProvider";
import { Badge, Card, ErrorMessage, useLang } from "../../components/ui";
import { SelectInput, TextArea, TextInput } from "../../components/inputs";
import { formatDateTime, formatRelative } from "../../i18n/format";

const KINDS: ActivityKind[] = ["note", "call", "email", "meeting", "task"];
const ICONS: Record<ActivityKind, string> = { note: "✎", call: "☎", email: "✉", meeting: "◷", task: "☐" };

// datetime-local gives local wall time without a zone; the API wants an absolute instant.
const toIso = (local: string) => (local ? new Date(local).toISOString() : null);

// The history of one lead, company or deal: log calls, emails, meetings and notes, and
// plan follow-up tasks that show up on the owner's dashboard until they are done.
export function Timeline({ entityType, entityId, canWrite }: { entityType: EntityType; entityId: string; canWrite: boolean }) {
  const { t } = useTranslation();
  const lng = useLang();
  const { me } = useAuth();
  const queryClient = useQueryClient();
  const key = ["activities", entityType, entityId];
  const items = useQuery({ queryKey: key, queryFn: () => activitiesApi.list(entityType, entityId) });

  const [kind, setKind] = useState<ActivityKind>("note");
  const [subject, setSubject] = useState("");
  const [body, setBody] = useState("");
  const [dueAt, setDueAt] = useState("");

  const refresh = async () => {
    await queryClient.invalidateQueries({ queryKey: key });
    await queryClient.invalidateQueries({ queryKey: ["dashboard"] });
    await queryClient.invalidateQueries({ queryKey: ["tasks"] });
  };

  const add = useMutation({
    mutationFn: () =>
      activitiesApi.create({
        entity_type: entityType,
        entity_id: entityId,
        kind,
        subject: subject.trim(),
        body: body.trim() || null,
        due_at: kind === "task" || kind === "meeting" ? toIso(dueAt) : null,
      }),
    onSuccess: async () => {
      setSubject("");
      setBody("");
      setDueAt("");
      await refresh();
    },
  });

  const toggle = useMutation({
    mutationFn: (a: Activity) => activitiesApi.update(a.id, { done: a.done_at === null }),
    onSuccess: refresh,
  });

  function submit(e: FormEvent) {
    e.preventDefault();
    add.mutate();
  }

  return (
    <Card title={t("activities.title")} testId="timeline">
      {canWrite && (
        <form className="form timeline-form" onSubmit={submit} data-testid="activity-form">
          <ErrorMessage error={add.error} />
          <div className="form-grid">
            <SelectInput label={t("activities.kind")} value={kind} onChange={(v) => setKind(v as ActivityKind)}>
              {KINDS.map((k) => (
                <option key={k} value={k}>
                  {t(`activities.kinds.${k}`)}
                </option>
              ))}
            </SelectInput>
            <TextInput label={t("activities.subject")} value={subject} onChange={setSubject} required />
            {(kind === "task" || kind === "meeting") && (
              <TextInput label={kind === "task" ? t("activities.due") : t("activities.when")} type="datetime-local" value={dueAt} onChange={setDueAt} required={kind === "task"} />
            )}
          </div>
          <TextArea label={t("activities.details")} value={body} onChange={setBody} rows={2} />
          <div className="form-actions">
            <button type="submit" className="button button-primary" disabled={add.isPending}>
              {kind === "task" ? t("activities.add_task") : t("activities.log")}
            </button>
          </div>
        </form>
      )}

      <ErrorMessage error={items.error ?? toggle.error} />
      {items.isPending ? (
        <p role="status">{t("common.loading")}</p>
      ) : items.data?.length === 0 ? (
        <p className="muted">{t("activities.empty")}</p>
      ) : (
        <ul className="timeline" data-testid="timeline-list">
          {items.data?.map((a) => {
            const openTask = a.kind === "task" && a.done_at === null;
            const mayToggle = a.kind === "task" && (canWrite || a.owner.id === me?.id || a.created_by.id === me?.id);
            return (
              <li key={a.id} className={openTask ? "timeline-open" : ""}>
                <span className="timeline-icon" aria-hidden="true">
                  {a.kind === "task" && a.done_at ? "☑" : ICONS[a.kind]}
                </span>
                <div className="timeline-body">
                  <div className="timeline-head">
                    <strong>{a.subject}</strong>
                    <Badge>{t(`activities.kinds.${a.kind}`)}</Badge>
                    {a.overdue && <Badge tone="warn">{t("activities.overdue")}</Badge>}
                  </div>
                  {a.body && <p className="timeline-text">{a.body}</p>}
                  <div className="muted small">
                    <bdi>{a.created_by.full_name}</bdi> · <bdi>{formatRelative(a.created_at, lng)}</bdi>
                    {a.due_at && ` · ${a.kind === "task" ? t("activities.due") : t("activities.when")}: ${formatDateTime(a.due_at, lng)}`}
                    {a.kind === "task" && a.owner.id !== a.created_by.id && ` · ${t("activities.assigned_to", { name: a.owner.full_name })}`}
                  </div>
                </div>
                {mayToggle && (
                  <button type="button" className="button button-small" disabled={toggle.isPending} onClick={() => toggle.mutate(a)}>
                    {a.done_at ? t("activities.reopen") : t("activities.mark_done")}
                  </button>
                )}
              </li>
            );
          })}
        </ul>
      )}
    </Card>
  );
}
