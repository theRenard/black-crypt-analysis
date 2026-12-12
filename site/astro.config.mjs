import { defineConfig } from 'astro/config';
import starlight from '@astrojs/starlight';

// Su GitLab Pages le variabili CI_* sono impostate in automatico.
const pagesUrl = process.env.CI_PAGES_URL ? new URL(process.env.CI_PAGES_URL) : null;

export default defineConfig({
  site: pagesUrl ? pagesUrl.origin : undefined,
  base: pagesUrl ? pagesUrl.pathname : '/',
  integrations: [
    starlight({
      title: 'Black Crypt',
      description: 'Diario del port di Black Crypt (Amiga, 1992) su Apple Silicon.',
      defaultLocale: 'root',
      locales: { root: { label: 'Italiano', lang: 'it' } },
      social: process.env.CI_PROJECT_URL
        ? [{ icon: 'gitlab', label: 'GitLab', href: process.env.CI_PROJECT_URL }]
        : [],
      sidebar: [
        { label: 'Il percorso', slug: 'percorso' },
        { label: 'Diario', items: [{ autogenerate: { directory: 'diario' } }] },
        { label: 'Note tecniche', items: [{ autogenerate: { directory: 'note' } }] },
      ],
    }),
  ],
});
