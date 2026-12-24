'use client';

import { useState, useSyncExternalStore } from 'react';
import { Icon, Label, dotTone, fillTone, type IconKind } from '@/components/hole-punch/primitives';

type Range = readonly [number, number];

type Hop = { kind: IconKind; label: string; sub?: string };

type Link = { label: string; wireless: boolean; ms: Range };

type Path = { title: string; nodes: Hop[]; links: Link[]; travel: number };

const ethernet: Link = { label: 'Ethernet', wireless: false, ms: [0, 1] };

const home: Path = {
  title: 'At home*',
  nodes: [
    { kind: 'switch', label: 'Switch' },
    { kind: 'wifi', label: 'Wi-Fi AP' },
    { kind: 'router', label: 'Router' },
    { kind: 'ps5', label: 'PS5' },
  ],
  links: [{ label: 'Wi-Fi', wireless: true, ms: [1, 5] }, ethernet, ethernet],
  travel: 1.4,
};

const away: Path = {
  title: 'Away from home',
  nodes: [
    { kind: 'switch', label: 'Switch' },
    { kind: 'tower', label: 'Cell tower' },
    { kind: 'router', label: 'Router' },
    { kind: 'ps5', label: 'PS5' },
  ],
  links: [{ label: 'Mobile data', wireless: true, ms: [25, 25] }, { label: 'Internet', wireless: false, ms: [25, 25] }, ethernet],
  travel: 2.4,
};

const formatRange = ([low, high]: Range) => (high <= 1 ? '< 1 ms' : high - low <= 1 ? `${low} ms` : `${low}–${high} ms`);

const total = (links: Link[]): Range => [links.reduce((sum, link) => sum + link.ms[0], 0), links.reduce((sum, link) => sum + link.ms[1], 0)];

function subscribeReducedMotion(onChange: () => void) {
  const query = window.matchMedia('(prefers-reduced-motion: reduce)');
  query.addEventListener('change', onChange);
  return () => query.removeEventListener('change', onChange);
}

function useReducedMotion() {
  return useSyncExternalStore(
    subscribeReducedMotion,
    () => window.matchMedia('(prefers-reduced-motion: reduce)').matches,
    () => false,
  );
}

const nodeX = (index: number, count: number) => 60 + (index * 600) / (count - 1);

function Packets({ from, to, y, tone, travel, still }: { from: number; to: number; y: number; tone: 'blue' | 'green'; travel: number; still: boolean }) {
  if (still) return null;
  return (
    <>
      {[0, 1, 2].map((slot) => (
        <circle key={slot} cx={0} cy={0} r={4} className={fillTone[tone]}>
          <animateMotion path={`M${from} ${y} H${to}`} dur={`${travel}s`} begin={`-${(slot * travel) / 3}s`} repeatCount="indefinite" />
        </circle>
      ))}
    </>
  );
}

function Route({ path, still }: { path: Path; still: boolean }) {
  const count = path.nodes.length;
  const first = nodeX(0, count);
  const last = nodeX(count - 1, count);
  return (
    <svg
      key={path.title}
      viewBox="0 0 720 116"
      className="w-full"
      role="img"
      aria-label={`${path.title}: ${path.nodes.map((node) => node.label).join(', ')}`}
    >
      {path.links.map((link, i) => {
        const from = nodeX(i, count) + 30;
        const to = nodeX(i + 1, count) - 30;
        const mid = (from + to) / 2;
        return (
          <g key={`${link.label}-${i}`}>
            <line
              x1={from}
              y1={34}
              x2={to}
              y2={34}
              strokeWidth={2}
              strokeLinecap="round"
              strokeDasharray={link.wireless ? '5 6' : undefined}
              className="stroke-fd-muted-foreground"
              opacity={0.8}
            />
            <Label x={mid} y={16} size={13}>
              {link.label}
            </Label>
            <Label x={mid} y={52} size={12.5} mono tone="amber">
              {formatRange(link.ms)}
            </Label>
          </g>
        );
      })}
      <Packets from={first} to={last} y={30} tone="blue" travel={path.travel} still={still} />
      <Packets from={last} to={first} y={38} tone="green" travel={path.travel} still={still} />
      {path.nodes.map((node, i) => (
        <g key={node.label}>
          <Icon kind={node.kind} cx={nodeX(i, count)} y={12} size={44} />
          <Label x={nodeX(i, count)} y={78} size={14}>
            {node.label}
          </Label>
          {node.sub && (
            <Label x={nodeX(i, count)} y={96} size={13} tone="blue">
              {node.sub}
            </Label>
          )}
        </g>
      ))}
    </svg>
  );
}

function Picker({ options, value, onChange }: { options: Path[]; value: Path; onChange: (path: Path) => void }) {
  return (
    <div className="flex flex-wrap items-center gap-1.5">
      <span className="me-1 text-sm text-fd-muted-foreground">Playing from</span>
      <div role="radiogroup" aria-label="Playing from" className="contents">
        {options.map((option) => {
          const active = option.title === value.title;
          return (
            <button
              key={option.title}
              type="button"
              role="radio"
              aria-checked={active}
              onClick={() => onChange(option)}
              className={`rounded-full border px-3 py-1 text-sm transition-colors ${
                active
                  ? 'border-[#2f6bff]/40 bg-[#2f6bff]/10 text-[#2f6bff] dark:text-[#7aa0ff]'
                  : 'border-fd-border text-fd-muted-foreground hover:text-fd-foreground'
              }`}
            >
              {option.title}
            </button>
          );
        })}
      </div>
    </div>
  );
}

function Legend() {
  return (
    <div className="flex flex-wrap items-center gap-x-5 gap-y-1 text-xs text-fd-muted-foreground">
      <span className="inline-flex items-center gap-1.5">
        <span className={`size-2 rounded-full ${dotTone.blue}`} />
        Your inputs
      </span>
      <span className="inline-flex items-center gap-1.5">
        <span className={`size-2 rounded-full ${dotTone.green}`} />
        Video and audio
      </span>
      <span className="inline-flex items-center gap-1.5">
        <span className="w-5 border-t-2 border-dashed border-fd-muted-foreground" />
        Wireless
      </span>
      <span className="inline-flex items-center gap-1.5">
        <span className="w-5 border-t-2 border-fd-muted-foreground" />
        Cable
      </span>
    </div>
  );
}

function Totals({ path }: { path: Path }) {
  return (
    <div className="mx-auto flex w-full max-w-sm flex-col gap-2 rounded-lg border border-fd-border bg-fd-background/50 p-4">
      <ul className="m-0 flex list-none flex-col gap-1 p-0 text-sm">
        {path.links.map((link, i) => (
          <li key={`${link.label}-${i}`} className="m-0 flex justify-between gap-3 p-0">
            <span className="text-fd-muted-foreground">{link.label}</span>
            <span className="font-mono text-xs text-fd-foreground">{formatRange(link.ms)}</span>
          </li>
        ))}
      </ul>
      <div className="flex justify-between gap-3 border-t border-fd-border pt-2">
        <span className="text-sm font-semibold text-fd-foreground">Round trip</span>
        <span className="font-mono text-sm font-semibold text-amber-600 dark:text-amber-400">{formatRange(total(path.links))}</span>
      </div>
    </div>
  );
}

const options: Path[] = [home, away];

export function NetworkPathDiagram() {
  const still = useReducedMotion();
  const [path, setPath] = useState<Path>(home);
  return (
    <figure className="not-prose my-6 flex flex-col gap-5 rounded-xl border border-fd-border bg-fd-card p-5">
      <p className="m-0 self-end text-sm font-medium text-emerald-500 dark:text-emerald-400">These numbers are for demonstration purposes only and will vary depending on your location and internet connection.</p>
      <Picker options={options} value={path} onChange={setPath} />
      <Route path={path} still={still} />
      <Legend />
      <Totals path={path} />
      <p className="m-0 text-xs text-fd-muted-foreground">* Assumes a well set-up home network.</p>
    </figure>
  );
}
