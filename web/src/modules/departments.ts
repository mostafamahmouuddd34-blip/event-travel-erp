import { useQuery } from "@tanstack/react-query";
import { adminApi } from "../api/endpoints";
import type { Department, Locale } from "../api/types";

export function useDepartments() {
  return useQuery({ queryKey: ["departments"], queryFn: adminApi.departments, staleTime: 10 * 60_000 });
}

export function departmentName(departments: Department[] | undefined, code: string | null, lng: Locale, none: string) {
  if (!code || code === "none") return none;
  const dept = departments?.find((d) => d.code === code);
  return dept ? dept.name[lng] : code;
}
