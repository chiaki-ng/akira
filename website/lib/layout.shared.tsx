import type { BaseLayoutProps } from 'fumadocs-ui/layouts/shared';
import { appName, basePath, gitConfig } from './shared';

export function baseOptions(): BaseLayoutProps {
  return {
    nav: {
      title: (
        <span className="akira-brand flex w-full flex-col items-center gap-1 text-center">
          <span className="flex items-center gap-2.5">
            <img src={`${basePath}/img/logo.jpg`} alt="" width={40} height={40} className="rounded-lg" />
            <span className="text-4xl leading-none font-bold tracking-tight">{appName}</span>
          </span>
          <span className="flex items-center gap-2 whitespace-nowrap text-sm font-normal text-fd-muted-foreground">
            A
            <img src={`${basePath}/img/chiaki-ng-logo-black.png`} alt="chiaki-ng" width={54} height={32} className="dark:hidden" />
            <img src={`${basePath}/img/chiaki-ng-logo-white.svg`} alt="chiaki-ng" width={54} height={32} className="hidden dark:block" />
            project
          </span>
        </span>
      ),
    },
    githubUrl: `https://github.com/${gitConfig.user}/${gitConfig.repo}`,
    themeSwitch: { enabled: false },
    links: [
      { text: 'chiaki-ng', url: 'https://github.com/chiaki-ng/chiaki-ng', external: true },
      { text: 'akira', url: 'https://github.com/chiaki-ng/akira', external: true },
      { text: 'akira (Switch 2)', url: 'https://github.com/chiaki-ng/akira-ounce', external: true },
    ],
  };
}
