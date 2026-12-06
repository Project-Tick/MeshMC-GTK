/**
 * Prefixes a root-absolute path with the configured base, so the site works
 * both at the root (custom domains) and under a path (GitLab Pages).
 */
export const withBase = (path: string) =>
	import.meta.env.BASE_URL.replace(/\/$/, "") + path;
