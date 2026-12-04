import type { ReactNode } from "react";
import { Field } from "./ui";

// Compact labelled inputs for record forms. Values are always strings in the form state;
// each form converts them to the API's types when it submits.

export function TextInput({
  label,
  value,
  onChange,
  type = "text",
  required,
  hint,
  ltr,
  placeholder,
  min,
  max,
  step,
  maxLength = 200,
  disabled,
}: {
  label: string;
  value: string;
  onChange: (value: string) => void;
  type?: "text" | "email" | "tel" | "url" | "date" | "datetime-local" | "number";
  required?: boolean;
  hint?: string;
  ltr?: boolean;
  placeholder?: string;
  min?: string;
  max?: string;
  step?: string;
  maxLength?: number;
  disabled?: boolean;
}) {
  return (
    <Field label={label} hint={hint}>
      {(id, hintId) => (
        <input
          id={id}
          type={type}
          required={required}
          value={value}
          dir={ltr ? "ltr" : undefined}
          placeholder={placeholder}
          min={min}
          max={max}
          step={step}
          maxLength={type === "text" || type === "email" || type === "url" || type === "tel" ? maxLength : undefined}
          aria-describedby={hintId}
          disabled={disabled}
          onChange={(e) => onChange(e.target.value)}
        />
      )}
    </Field>
  );
}

export function TextArea({
  label,
  value,
  onChange,
  rows = 3,
  required,
}: {
  label: string;
  value: string;
  onChange: (value: string) => void;
  rows?: number;
  required?: boolean;
}) {
  return (
    <Field label={label}>
      {(id) => (
        <textarea id={id} rows={rows} required={required} value={value} maxLength={10000} onChange={(e) => onChange(e.target.value)} />
      )}
    </Field>
  );
}

export function SelectInput({
  label,
  value,
  onChange,
  required,
  children,
  hint,
}: {
  label: string;
  value: string;
  onChange: (value: string) => void;
  required?: boolean;
  children: ReactNode;
  hint?: string;
}) {
  return (
    <Field label={label} hint={hint}>
      {(id, hintId) => (
        <select id={id} required={required} value={value} aria-describedby={hintId} onChange={(e) => onChange(e.target.value)}>
          {children}
        </select>
      )}
    </Field>
  );
}

// Optional text: empty input means "no value" for the API.
export const orNull = (value: string): string | null => (value.trim() === "" ? null : value.trim());
export const intOrNull = (value: string): number | null => (value.trim() === "" ? null : Number.parseInt(value, 10));
