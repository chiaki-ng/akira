import type { ReactNode } from 'react';
import { BsNintendoSwitch } from 'react-icons/bs';
import { FaLinux, FaWindows } from 'react-icons/fa';
import { basePath } from '@/lib/shared';

function ProjectCard({ href, logo, title, platforms }: { href: string; logo: ReactNode; title: string; platforms: ReactNode }) {
  return (
    <a
      href={href}
      className="not-prose my-4 flex items-center gap-5 rounded-xl border border-fd-border bg-fd-card p-5 no-underline transition-colors hover:bg-fd-accent"
    >
      <span className="flex w-[88px] shrink-0 justify-center">{logo}</span>
      <span className="flex min-w-0 flex-col gap-2">
        <span className="text-lg font-semibold text-fd-foreground">{title}</span>
        <span className="flex items-center gap-3 text-2xl text-fd-muted-foreground">{platforms}</span>
      </span>
    </a>
  );
}

function AkiraLogo() {
  return <img src={`${basePath}/img/logo.jpg`} alt="akira" width={52} height={52} className="rounded-lg" />;
}

export function ChiakiNgDesktopCard() {
  return (
    <ProjectCard
      href="https://github.com/chiaki-ng/chiaki-ng/releases"
      title="chiaki-ng on desktop"
      logo={<ChiakiNgLogo />}
      platforms={
        <>
          <FaWindows title="Windows" />
          <FaLinux title="Linux" />
        </>
      }
    />
  );
}

function ChiakiNgLogo() {
  return (
    <>
      <img src={`${basePath}/img/chiaki-ng-logo-black.png`} alt="chiaki-ng" width={88} height={52} className="dark:hidden" />
      <img src={`${basePath}/img/chiaki-ng-logo-white.svg`} alt="chiaki-ng" width={88} height={52} className="hidden dark:block" />
    </>
  );
}

const appStoreBadge = 'https://toolbox.marketingtools.apple.com/api/v2/badges/download-on-the-app-store';

export function ChiakiNgAppStoreCard() {
  return (
    <div className="not-prose my-4 flex items-center gap-5 rounded-xl border border-fd-border bg-fd-card p-5">
      <span className="flex w-[88px] shrink-0 justify-center">
        <ChiakiNgLogo />
      </span>
      <span className="flex min-w-0 flex-col gap-2">
        <span className="text-lg font-semibold text-fd-foreground">chiaki-ng on the Apple App Store</span>
        <span className="text-sm text-fd-muted-foreground">iOS and iPadOS · macOS (soon)</span>
        <a href="https://apps.apple.com/us/app/chiaki-ng/id6829672217" className="w-fit">
          <img src={`${appStoreBadge}/black/en-us`} alt="Download on the App Store" height={40} className="h-10 w-auto dark:hidden" />
          <img src={`${appStoreBadge}/white/en-us`} alt="Download on the App Store" height={40} className="hidden h-10 w-auto dark:block" />
        </a>
      </span>
    </div>
  );
}

function PlatformLink({ href, label }: { href: string; label: string }) {
  return (
    <a
      href={href}
      className="flex items-center gap-1.5 rounded-lg border border-fd-border px-2.5 py-1 text-sm font-medium text-fd-muted-foreground no-underline transition-colors hover:bg-fd-accent hover:text-fd-foreground"
    >
      <BsNintendoSwitch className="text-xl" aria-hidden />
      {label}
    </a>
  );
}

export function AkiraCard() {
  return (
    <div className="not-prose my-4 flex items-center gap-5 rounded-xl border border-fd-border bg-fd-card p-5">
      <span className="flex w-[88px] shrink-0 justify-center">
        <AkiraLogo />
      </span>
      <span className="flex min-w-0 flex-col gap-2">
        <span className="text-lg font-semibold text-fd-foreground">akira</span>
        <span className="flex flex-wrap items-center gap-2">
          <PlatformLink href="https://github.com/chiaki-ng/akira/releases" label={'Switch ("NX")'} />
          <PlatformLink href="https://github.com/chiaki-ng/akira-ounce/releases" label={'Switch 2 ("Ounce")'} />
        </span>
      </span>
    </div>
  );
}

const affiliatedProjects = [
  {
    name: 'PXPlay',
    author: 'grill2010',
    href: 'https://streamingdv.com/home-aspire.html',
    logo: 'https://cdn2.steamgriddb.com/icon_thumb/5f2e8fb6fcccffa6b083f5b411e11221.png',
  },
  {
    name: 'Pylux',
    author: 'Forward Technologies LLC',
    href: 'https://github.com/ForWard-Technologies-LLC/Pylux',
    logo: 'https://raw.githubusercontent.com/ForWard-Technologies-LLC/Pylux/master/pylux-logo.png',
  },
];

export function AffiliatedProjects() {
  return (
    <div className="not-prose my-4 grid grid-cols-2 gap-3 sm:grid-cols-4">
      {affiliatedProjects.map((project) => (
        <a
          key={project.name}
          href={project.href}
          className="flex flex-col items-center gap-2 rounded-xl border border-fd-border bg-fd-card p-4 text-center no-underline transition-colors hover:bg-fd-accent"
        >
          <img src={project.logo} alt="" width={64} height={64} className="size-16 rounded-2xl object-cover" />
          <span className="text-sm font-semibold text-fd-foreground">{project.name}</span>
          <span className="text-xs text-fd-muted-foreground">{project.author}</span>
        </a>
      ))}
    </div>
  );
}
