import type { ReactNode } from 'react';
import type { IconType } from 'react-icons';
import { BsNintendoSwitch } from 'react-icons/bs';
import { LuGlobe, LuLaptop, LuRadioTower, LuRouter, LuServer, LuSmartphone, LuTv, LuWifi } from 'react-icons/lu';
import { SiPlaystation5 } from 'react-icons/si';

export type Tone = 'blue' | 'green' | 'red' | 'amber' | 'plain';

export type Point = readonly [number, number];

export const strokeTone: Record<Tone, string> = {
  blue: 'stroke-[#2f6bff] dark:stroke-[#7aa0ff]',
  green: 'stroke-emerald-600 dark:stroke-emerald-400',
  red: 'stroke-red-500 dark:stroke-red-400',
  amber: 'stroke-amber-600 dark:stroke-amber-400',
  plain: 'stroke-fd-border',
};

export const fillTone: Record<Tone, string> = {
  blue: 'fill-[#2f6bff] dark:fill-[#7aa0ff]',
  green: 'fill-emerald-600 dark:fill-emerald-400',
  red: 'fill-red-500 dark:fill-red-400',
  amber: 'fill-amber-600 dark:fill-amber-400',
  plain: 'fill-fd-muted-foreground',
};

export const textTone: Record<Tone, string> = {
  blue: 'text-[#2f6bff] dark:text-[#7aa0ff]',
  green: 'text-emerald-600 dark:text-emerald-400',
  red: 'text-red-500 dark:text-red-400',
  amber: 'text-amber-600 dark:text-amber-400',
  plain: 'text-fd-muted-foreground',
};

export const dotTone: Record<Tone, string> = {
  blue: 'bg-[#2f6bff] dark:bg-[#7aa0ff]',
  green: 'bg-emerald-600 dark:bg-emerald-400',
  red: 'bg-red-500 dark:bg-red-400',
  amber: 'bg-amber-600 dark:bg-amber-400',
  plain: 'bg-fd-muted-foreground',
};

export const badgeTone: Record<Tone, string> = {
  blue: 'border-[#2f6bff]/30 bg-[#2f6bff]/10 text-[#2f6bff] dark:text-[#7aa0ff]',
  green: 'border-emerald-500/30 bg-emerald-500/10 text-emerald-600 dark:text-emerald-400',
  red: 'border-red-500/30 bg-red-500/10 text-red-500 dark:text-red-400',
  amber: 'border-amber-500/30 bg-amber-500/10 text-amber-600 dark:text-amber-400',
  plain: 'border-fd-border bg-fd-secondary text-fd-muted-foreground',
};

export function Device({ x, y, w, label }: { x: number; y: number; w: number; label: string }) {
  return (
    <g>
      <rect x={x} y={y} width={w} height={28} rx={6} strokeWidth={1} className="fill-fd-secondary stroke-fd-border" />
      <text
        x={x + w / 2}
        y={y + 14}
        textAnchor="middle"
        dominantBaseline="central"
        fontSize={15}
        fontWeight={500}
        className="fill-fd-foreground"
      >
        {label}
      </text>
    </g>
  );
}

export function Nat({ x, y, w, label = 'NAT', tone = 'plain' }: { x: number; y: number; w: number; label?: string; tone?: Tone }) {
  return (
    <g>
      <rect x={x} y={y + 3} width={w} height={22} rx={11} strokeWidth={1} className={`fill-fd-card ${strokeTone[tone]}`} />
      <text
        x={x + w / 2}
        y={y + 14}
        textAnchor="middle"
        dominantBaseline="central"
        fontSize={13}
        className={tone === 'plain' ? 'fill-fd-muted-foreground' : fillTone[tone]}
      >
        {label}
      </text>
    </g>
  );
}

export function Unknown({ x, y, w, label }: { x: number; y: number; w: number; label: string }) {
  return (
    <g>
      <rect x={x} y={y} width={w} height={28} rx={6} strokeWidth={1} strokeDasharray="3 3" className={`fill-none ${strokeTone.amber}`} />
      <text x={x + w / 2} y={y + 14} textAnchor="middle" dominantBaseline="central" fontSize={15} className={fillTone.amber}>
        {label}
      </text>
    </g>
  );
}

function Head({ tip, from, tone }: { tip: Point; from: Point; tone: Tone }) {
  const angle = Math.atan2(tip[1] - from[1], tip[0] - from[0]);
  const back = 6;
  const half = 3;
  const bx = tip[0] - back * Math.cos(angle);
  const by = tip[1] - back * Math.sin(angle);
  const px = half * Math.sin(angle);
  const py = half * Math.cos(angle);
  return <polygon points={`${tip[0]},${tip[1]} ${bx + px},${by - py} ${bx - px},${by + py}`} className={fillTone[tone]} />;
}

export function Arrow({
  from,
  to,
  tone,
  flow = false,
  broken = false,
  both = false,
}: {
  from: Point;
  to: Point;
  tone: Tone;
  flow?: boolean;
  broken?: boolean;
  both?: boolean;
}) {
  return (
    <g>
      <line
        x1={from[0]}
        y1={from[1]}
        x2={to[0]}
        y2={to[1]}
        strokeWidth={1.5}
        strokeDasharray={flow ? '5 5' : broken ? '2 4' : undefined}
        strokeLinecap="round"
        className={`${strokeTone[tone]} ${flow ? 'motion-safe:animate-hp-flow' : ''}`}
      />
      <Head tip={to} from={from} tone={tone} />
      {both && <Head tip={from} from={to} tone={tone} />}
    </g>
  );
}

export function Wire({ from, to }: { from: Point; to: Point }) {
  return <line x1={from[0]} y1={from[1]} x2={to[0]} y2={to[1]} strokeWidth={2} strokeLinecap="round" className="stroke-fd-muted-foreground/70" />;
}

export function Label({
  x,
  y,
  children,
  tone = 'plain',
  anchor = 'middle',
  mono = false,
  size = 14,
}: {
  x: number;
  y: number;
  children: ReactNode;
  tone?: Tone;
  anchor?: 'start' | 'middle' | 'end';
  mono?: boolean;
  size?: number;
}) {
  return (
    <text
      x={x}
      y={y}
      textAnchor={anchor}
      dominantBaseline="central"
      fontSize={size}
      className={`${mono ? 'font-mono' : ''} ${fillTone[tone]}`}
    >
      {children}
    </text>
  );
}

export function Section({ title, aside, children }: { title: string; aside?: ReactNode; children: ReactNode }) {
  return (
    <section className="flex flex-col gap-3">
      <div className="flex items-center justify-between gap-3">
        <h4 className="m-0 text-sm font-medium uppercase tracking-wider text-fd-muted-foreground">{title}</h4>
        {aside}
      </div>
      {children}
    </section>
  );
}

export type IconKind = 'switch' | 'ps5' | 'router' | 'server' | 'cloud' | 'phone' | 'wifi' | 'tower' | 'laptop' | 'tv';

const icons: Record<IconKind, IconType> = {
  switch: BsNintendoSwitch,
  ps5: SiPlaystation5,
  router: LuRouter,
  server: LuServer,
  cloud: LuGlobe,
  phone: LuSmartphone,
  wifi: LuWifi,
  tower: LuRadioTower,
  laptop: LuLaptop,
  tv: LuTv,
};

export function Icon({ kind, cx, y, size = 44, tone = 'plain' }: { kind: IconKind; cx: number; y: number; size?: number; tone?: Tone }) {
  const Glyph = icons[kind];
  return <Glyph x={cx - size / 2} y={y} size={size} className={tone === 'plain' ? 'text-fd-foreground' : textTone[tone]} />;
}

export function DeviceGlyph({ kind, className }: { kind: IconKind; className?: string }) {
  const Glyph = icons[kind];
  return <Glyph aria-hidden className={className} />;
}
