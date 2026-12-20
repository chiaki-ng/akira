import defaultMdxComponents from 'fumadocs-ui/mdx';
import * as TabsComponents from 'fumadocs-ui/components/tabs';
import { Accordion, Accordions } from 'fumadocs-ui/components/accordion';
import type { MDXComponents } from 'mdx/types';
import { AccountIdConverter } from '@/components/account-id-converter';
import { Device } from '@/components/device';
import { DiscoveryDiagram } from '@/components/discovery/diagram';
import { DhcpDiagram } from '@/components/dhcp/diagram';
import { DiscordBadge } from '@/components/discord-badge';
import { AffiliatedProjects, AkiraCard, ChiakiNgAppStoreCard, ChiakiNgDesktopCard } from '@/components/platform-card';
import { HolePunchDiagram } from '@/components/hole-punch/diagram';
import { NetworkPathDiagram } from '@/components/net-path/diagram';

export function getMDXComponents(components?: MDXComponents) {
  return {
    ...defaultMdxComponents,
    ...TabsComponents,
    Accordion,
    Accordions,
    Device,
    HolePunchDiagram,
    DhcpDiagram,
    DiscoveryDiagram,
    AccountIdConverter,
    DiscordBadge,
    ChiakiNgDesktopCard,
    AkiraCard,
    ChiakiNgAppStoreCard,
    AffiliatedProjects,
    NetworkPathDiagram,
    ...components,
  } satisfies MDXComponents;
}

export const useMDXComponents = getMDXComponents;

declare global {
  type MDXProvidedComponents = ReturnType<typeof getMDXComponents>;
}
