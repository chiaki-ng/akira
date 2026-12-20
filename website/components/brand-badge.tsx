import { basePath } from '@/lib/shared';

export function BrandBadge() {
  return (
    <div
      aria-label="chiaki-ng × akira"
      className="pointer-events-none fixed right-4 bottom-4 z-40 flex items-center gap-2.5 rounded-xl border border-fd-border bg-fd-card/80 px-3 py-2 shadow-lg backdrop-blur-md"
    >
      <img src={`${basePath}/img/chiaki-ng-logo-black.png`} alt="" width={54} height={32} className="dark:hidden" />
      <img src={`${basePath}/img/chiaki-ng-logo-white.svg`} alt="" width={54} height={32} className="hidden dark:block" />
      <span aria-hidden className="text-sm text-fd-muted-foreground">
        ×
      </span>
      <img src={`${basePath}/img/logo.jpg`} alt="" width={32} height={32} className="rounded-md" />
    </div>
  );
}
