# Website

The Akira docs, built with [Fumadocs](https://fumadocs.dev) on Next.js and exported as a static site to GitHub Pages under `/akira/`.

Pages live in `content/docs/`, and each folder's `meta.json` sets the sidebar order. Images go in `public/img/` and are linked as `/img/...`.

```bash
npm install
npm run dev
```

Open http://localhost:3000/akira/.

```bash
npm run build
```

`build` writes the static site to `out/`, which the Docs workflow publishes on every push to `master` that touches `website/`.
