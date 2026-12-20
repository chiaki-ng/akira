'use client';

import { useId, useState, useSyncExternalStore, type ReactNode } from 'react';
import {
  DeviceGlyph,
  Icon,
  Label,
  Section,
  Wire,
  badgeTone,
  dotTone,
  fillTone,
  strokeTone,
  type IconKind,
  type Tone,
} from './primitives';

type NatKind = 'full' | 'restricted' | 'port' | 'symmetric';

type LegStatus = 'pass' | 'block';

type Leg = { status: LegStatus; text: string };

type Verdict = 'works' | 'fails';

type Outcome = {
  verdict: Verdict;
  summary: string;
  out: Leg;
  back: Leg;
  reply?: Leg;
};

type Side = { home: NatKind; cgnat: NatKind | null };

const natKinds: { id: NatKind; name: string; short: string; rule: string }[] = [
  { id: 'full', name: 'Full cone', short: 'full cone', rule: 'One public port for everything. Lets anyone in.' },
  { id: 'restricted', name: 'Restricted', short: 'restricted', rule: 'One public port for everything. Lets in IPs it has sent to.' },
  { id: 'port', name: 'Port-restricted', short: 'port-restr.', rule: 'One public port for everything. Lets in the exact IP and port it has sent to.' },
  { id: 'symmetric', name: 'Symmetric', short: 'symmetric', rule: 'A new public port for each destination. Lets in the exact IP and port it has sent to.' },
];

const strictness: Record<NatKind, number> = { full: 0, restricted: 1, port: 2, symmetric: 3 };

const statusTone: Record<LegStatus, Tone> = { pass: 'green', block: 'red' };

const statusGlyph: Record<LegStatus, string> = { pass: '✓', block: '✕' };

const verdictStyle: Record<Verdict, { tone: Tone; label: string }> = {
  works: { tone: 'green', label: 'Should connect' },
  fails: { tone: 'red', label: 'Won’t connect' },
};

const unconfirmed = 'A real PS5 hasn’t been seen doing this, so assume it doesn’t.';

const natName = (kind: NatKind) => natKinds.find((entry) => entry.id === kind)?.short ?? 'NAT';

class Scenario {
  private readonly client: NatKind;
  private readonly ps5: NatKind;
  readonly offerHolds: boolean;

  constructor(clientSide: Side, ps5Side: Side, offerHolds: boolean) {
    this.client = Scenario.effective(clientSide);
    this.ps5 = Scenario.effective(ps5Side);
    this.offerHolds = offerHolds && this.ps5 !== 'symmetric';
  }

  static effective(side: Side): NatKind {
    if (!side.cgnat) return side.home;
    return strictness[side.cgnat] > strictness[side.home] ? side.cgnat : side.home;
  }

  get clientPort() {
    return this.client === 'symmetric' ? ':62004' : ':62000';
  }

  get ps5Port() {
    return this.offerHolds ? ':9303' : ':59317';
  }

  private get out(): Leg {
    if (!this.offerHolds) {
      if (this.ps5 === 'symmetric') {
        return { status: 'block', text: 'The PS5’s NAT gave this conversation its own new port (:59317), so nothing answers at :9303.' };
      }
      return { status: 'block', text: 'Nothing answers at the address the PS5 offered, so the probe is dropped.' };
    }
    if (this.client === 'symmetric') {
      return {
        status: 'block',
        text: `It leaves from :62004, not the Switch’s main offered address. The PS5 would have to answer an address it only knows from the Switch’s guesses, or one it was never offered. ${unconfirmed}`,
      };
    }
    if (this.ps5 === 'full') return { status: 'pass', text: 'Full cone lets anyone in, and the PS5 answers a probe from the Switch’s offered address.' };
    if (this.ps5 === 'restricted') return { status: 'pass', text: 'The PS5 has probed the Switch’s offered address, so the Switch’s IP gets in.' };
    return { status: 'pass', text: 'The PS5 has probed exactly :62000, the Switch’s offered address, so it gets in.' };
  }

  private get back(): Leg {
    if (this.client === 'symmetric') {
      return {
        status: 'block',
        text: `The Switch’s NAT only lets in :62004. The PS5 would have to probe the Switch’s guessed ports and hit that one. ${unconfirmed}`,
      };
    }
    if (this.client === 'full') return { status: 'pass', text: 'Full cone lets anyone in.' };
    if (this.client === 'restricted') return { status: 'pass', text: 'The Switch has sent to the PS5’s IP, so any port from it gets in.' };
    if (!this.offerHolds) return { status: 'block', text: 'It comes from :59317, but the Switch has only sent to :9303, so it’s dropped.' };
    return { status: 'pass', text: 'The Switch has sent to exactly :9303, so it gets in.' };
  }

  resolve(): Outcome {
    const out = this.out;
    const back = this.back;
    if (out.status === 'pass' && back.status === 'pass') return { verdict: 'works', summary: 'Both probes get through.', out, back };
    if (!this.offerHolds && back.status === 'pass') {
      return {
        verdict: 'fails',
        summary: 'Only a port the PS5 never offered gets through.',
        out,
        back,
        reply: {
          status: 'block',
          text: `The Switch answers :59317, but the PS5 would have to accept a connection on a port it didn’t offer. ${unconfirmed}`,
        },
      };
    }
    return { verdict: 'fails', summary: 'Neither probe gets in, and there is no relay to fall back on.', out, back };
  }
}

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

function Picker({ label, value, onChange }: { label: string; value: NatKind; onChange: (kind: NatKind) => void }) {
  const id = useId();
  const rule = natKinds.find((kind) => kind.id === value)?.rule;
  return (
    <div className="flex min-w-0 flex-col gap-1.5">
      <span id={id} className="text-sm font-medium text-fd-foreground">
        {label}
      </span>
      <div role="radiogroup" aria-labelledby={id} className="grid grid-cols-2 gap-0.5 rounded-lg bg-fd-secondary p-0.5">
        {natKinds.map((kind) => {
          const active = kind.id === value;
          return (
            <button
              key={kind.id}
              type="button"
              role="radio"
              aria-checked={active}
              onClick={() => onChange(kind.id)}
              className={`rounded-md px-2 py-1 text-sm transition-colors ${
                active ? 'bg-fd-background text-fd-foreground shadow-sm' : 'text-fd-muted-foreground hover:text-fd-foreground'
              }`}
            >
              {kind.name}
            </button>
          );
        })}
      </div>
      <span className="text-xs text-fd-muted-foreground">{rule}</span>
    </div>
  );
}

function Packet({ from, to, y, tone, delay, still }: { from: number; to: number; y: number; tone: Tone; delay: number; still: boolean }) {
  if (still) return <circle cx={to} cy={y} r={4} className={fillTone[tone]} />;
  return (
    <circle cx={from} cy={y} r={4} opacity={0} className={fillTone[tone]}>
      <animate attributeName="cx" values={`${from};${to};${to}`} keyTimes="0;0.55;1" dur="2.6s" begin={`${delay}s`} repeatCount="indefinite" />
      <animate attributeName="opacity" values="0;1;1;0;0" keyTimes="0;0.06;0.55;0.68;1" dur="2.6s" begin={`${delay}s`} repeatCount="indefinite" />
    </circle>
  );
}

function Mark({ x, y }: { x: number; y: number }) {
  return (
    <g className={strokeTone.red} strokeWidth={1.8} strokeLinecap="round">
      <line x1={x - 3.5} y1={y - 3.5} x2={x + 3.5} y2={y + 3.5} />
      <line x1={x + 3.5} y1={y - 3.5} x2={x - 3.5} y2={y + 3.5} />
    </g>
  );
}

function Lane({
  y,
  from,
  to,
  status,
  delay,
  still,
  track = true,
}: {
  y: number;
  from: number;
  to: number;
  status: LegStatus;
  delay: number;
  still: boolean;
  track?: boolean;
}) {
  const dir = from < to ? 1 : -1;
  const end = status === 'pass' ? to : to - 18 * dir;
  return (
    <g>
      {track && (
        <line
          x1={from}
          y1={y}
          x2={to}
          y2={y}
          strokeWidth={1.5}
          strokeDasharray="1 5"
          strokeLinecap="round"
          className="stroke-fd-muted-foreground/60"
        />
      )}
      <Packet from={from} to={end} y={y} tone={statusTone[status]} delay={delay} still={still} />
      {status === 'block' && <Mark x={to - 7 * dir} y={y} />}
    </g>
  );
}

function Step({ title, leg }: { title: string; leg: Leg }) {
  const tone = statusTone[leg.status];
  return (
    <li className="m-0 grid grid-cols-[1.25rem_1fr] items-start gap-3 p-0 text-start">
      <span className={`mt-0.5 flex size-5 items-center justify-center rounded-full border text-xs font-bold ${badgeTone[tone]}`}>
        {statusGlyph[leg.status]}
      </span>
      <span className="flex min-w-0 flex-col gap-0.5">
        <span className="font-mono text-xs text-fd-foreground">{title}</span>
        <span className="text-sm text-fd-muted-foreground">{leg.text}</span>
      </span>
    </li>
  );
}

function Check({
  checked,
  disabled = false,
  onChange,
  children,
}: {
  checked: boolean;
  disabled?: boolean;
  onChange: (value: boolean) => void;
  children: ReactNode;
}) {
  return (
    <label className={`flex items-start gap-2 text-xs text-fd-muted-foreground ${disabled ? 'opacity-50' : 'cursor-pointer'}`}>
      <input
        type="checkbox"
        checked={checked}
        disabled={disabled}
        onChange={(event) => onChange(event.target.checked)}
        className="mt-px size-3.5 shrink-0 accent-[#2f6bff]"
      />
      <span>{children}</span>
    </label>
  );
}

function SideControls({
  title,
  device,
  side,
  onChange,
  children,
}: {
  title: string;
  device: IconKind;
  side: Side;
  onChange: (side: Side) => void;
  children?: ReactNode;
}) {
  return (
    <div className="flex flex-col gap-3 rounded-lg border border-fd-border bg-fd-background/50 p-4">
      <div className="flex items-center gap-2.5 border-b border-fd-border pb-3">
        <DeviceGlyph kind={device} className="size-6 text-fd-foreground" />
        <span className="text-base font-semibold text-fd-foreground">{title}</span>
      </div>
      <Picker label="Home NAT" value={side.home} onChange={(home) => onChange({ ...side, home })} />
      <Check checked={side.cgnat !== null} onChange={(on) => onChange({ ...side, cgnat: on ? 'port' : null })}>
        Also behind the ISP’s CGNAT
      </Check>
      {side.cgnat && <Picker label="ISP’s CGNAT" value={side.cgnat} onChange={(cgnat) => onChange({ ...side, cgnat })} />}
      {children}
    </div>
  );
}

function Chain({ side, mirror }: { side: Side; mirror: boolean }) {
  const at = (x: number) => (mirror ? 720 - x : x);
  return (
    <g>
      <Icon kind={mirror ? 'ps5' : 'switch'} cx={at(46)} y={22} />
      <Wire from={[at(74), 50]} to={[at(132), 50]} />
      <Icon kind="router" cx={at(150)} y={22} />
      <Label x={at(150)} y={80} size={13}>
        {natName(side.home)}
      </Label>
      {side.cgnat && (
        <>
          <Wire from={[at(168), 50]} to={[at(227), 50]} />
          <Icon kind="router" cx={at(245)} y={22} tone="amber" />
          <Label x={at(245)} y={80} size={13} tone="amber">
            CGNAT
          </Label>
          <Label x={at(245)} y={97} size={13} tone="amber">
            {natName(side.cgnat)}
          </Label>
        </>
      )}
      <Label x={at(46)} y={80} size={14.5}>
        {mirror ? 'PS5' : 'Switch'}
      </Label>
    </g>
  );
}

const assumptions = [
  'The PS5 only does what a real PS5 has been seen doing: it offers its public IP and LAN address on port 9303 with no guessed ports, probes the Switch’s main offered address, and answers probes that reach :9303 from it. Anything else is treated as no.',
  'NATs are shown as the four classic types. Real routers mix these rules, and some symmetric NATs keep the original port for their first connection.',
  'With CGNAT, each side behaves like the stricter of its two NATs.',
];

export function NatSimulator() {
  const [client, setClient] = useState<Side>({ home: 'symmetric', cgnat: null });
  const [ps5, setPs5] = useState<Side>({ home: 'full', cgnat: null });
  const [offerHolds, setOfferHolds] = useState(true);
  const still = useReducedMotion();

  const scenario = new Scenario(client, ps5, offerHolds);
  const outcome = scenario.resolve();
  const verdict = verdictStyle[outcome.verdict];
  const ps5Symmetric = Scenario.effective(ps5) === 'symmetric';
  const key = JSON.stringify([client, ps5, scenario.offerHolds]);
  const left = (client.cgnat ? 245 : 150) + 30;
  const right = 720 - (ps5.cgnat ? 245 : 150) - 30;

  return (
    <Section title="Try a combination">
      <div className="grid gap-3 sm:grid-cols-2">
        <SideControls title="Switch" device="switch" side={client} onChange={setClient} />
        <SideControls title="PS5" device="ps5" side={ps5} onChange={setPs5}>
          <Check checked={scenario.offerHolds} disabled={ps5Symmetric} onChange={setOfferHolds}>
            The address the PS5 offers (public IP, port <code className="text-xs">9303</code>) is what the Switch really sees
          </Check>
        </SideControls>
      </div>

      <svg key={key} viewBox="0 0 720 106" className="w-full" role="img" aria-label={`${verdict.label}: ${outcome.summary}`}>
        <Label x={left - 30} y={10} mono size={13}>{`public ${scenario.clientPort}`}</Label>
        <Label x={right + 30} y={10} mono size={13}>{`public ${scenario.ps5Port}`}</Label>
        <Chain side={client} mirror={false} />
        <Chain side={ps5} mirror />
        <Lane y={44} from={left} to={right} status={outcome.out.status} delay={0} still={still} />
        <Lane y={57} from={right} to={left} status={outcome.back.status} delay={0.3} still={still} />
        {outcome.reply && <Lane y={44} from={left} to={right} status={outcome.reply.status} delay={1.3} still={still} track={false} />}
        <Label x={360} y={80} size={12.5}>
          internet
        </Label>
      </svg>

      <div className="mx-auto flex w-full max-w-xl flex-col items-center gap-4 rounded-lg border border-fd-border bg-fd-background/50 p-5 text-center">
        <span className={`inline-flex items-center gap-1.5 rounded-full border px-3 py-1 text-base font-semibold ${badgeTone[verdict.tone]}`}>
          <span className={`size-2 rounded-full ${dotTone[verdict.tone]}`} />
          {verdict.label}
        </span>
        <p className="m-0 text-base text-fd-foreground">{outcome.summary}</p>
        <ul className="m-0 flex w-full list-none flex-col gap-3 border-t border-fd-border p-0 pt-4">
          <Step title={`Switch ${scenario.clientPort} → PS5 :9303`} leg={outcome.out} />
          <Step title={`PS5 ${scenario.ps5Port} → Switch`} leg={outcome.back} />
          {outcome.reply && <Step title="answer to the address actually seen" leg={outcome.reply} />}
        </ul>
      </div>

      <ul className="m-0 flex list-disc flex-col gap-1 ps-4 text-xs text-fd-muted-foreground">
        {assumptions.map((line) => (
          <li key={line} className="m-0">
            {line}
          </li>
        ))}
      </ul>
    </Section>
  );
}
