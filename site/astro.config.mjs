import { defineConfig } from 'astro/config';
import starlight from '@astrojs/starlight';

// URL and base derived from the CI environment (GitHub Actions or GitLab Pages).
let site, base = '/', repoUrl, icon = 'github';
if (process.env.GITHUB_REPOSITORY) {
  const [owner, repo] = process.env.GITHUB_REPOSITORY.split('/');
  site = `https://${owner}.github.io`;
  base = repo.toLowerCase() === `${owner}.github.io`.toLowerCase() ? '/' : `/${repo}`;
  repoUrl = `https://github.com/${process.env.GITHUB_REPOSITORY}`;
} else if (process.env.CI_PAGES_URL) {
  const u = new URL(process.env.CI_PAGES_URL);
  site = u.origin;
  base = u.pathname;
  repoUrl = process.env.CI_PROJECT_URL;
  icon = 'gitlab';
}

export default defineConfig({
  site,
  base,
  integrations: [
    starlight({
      title: 'Black Crypt',
      description: 'Journal of the Black Crypt (Amiga, 1992) port to Apple Silicon.',
      defaultLocale: 'root',
      locales: { root: { label: 'English', lang: 'en' } },
      social: repoUrl ? [{ icon, label: icon === 'github' ? 'GitHub' : 'GitLab', href: repoUrl }] : [],
      sidebar: [
        { label: 'The journey', slug: 'journey' },
        { label: 'Journal', items: [{ autogenerate: { directory: 'diary' } }] },
        { label: 'Technical notes', items: [{ autogenerate: { directory: 'notes' } }] },
      ],
    }),
  ],
});
