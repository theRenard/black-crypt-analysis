import { defineConfig } from 'astro/config';
import starlight from '@astrojs/starlight';

// URL e base ricavati dall'ambiente di CI (GitHub Actions o GitLab Pages).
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
      description: 'Diario del port di Black Crypt (Amiga, 1992) su Apple Silicon.',
      defaultLocale: 'root',
      locales: { root: { label: 'Italiano', lang: 'it' } },
      social: repoUrl ? [{ icon, label: icon === 'github' ? 'GitHub' : 'GitLab', href: repoUrl }] : [],
      sidebar: [
        { label: 'Il percorso', slug: 'percorso' },
        { label: 'Diario', items: [{ autogenerate: { directory: 'diario' } }] },
        { label: 'Note tecniche', items: [{ autogenerate: { directory: 'note' } }] },
      ],
    }),
  ],
});
