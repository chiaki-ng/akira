'use client';

import { useId, useState, type ReactNode } from 'react';
import { Arrow, Icon, Label, Section, Wire, badgeTone, dotTone, strokeTone, type IconKind } from '@/components/hole-punch/primitives';

type Mode = 'broadcast' | 'unicast';

type Prefix = 24 | 28;

type Ps5Spot = 'inside' | 'outside' | 'remote';

type UnicastEntry = 'none' | 'single' | 'subnet';

type RemoteSpot = 99 | 120;

type Host = { kind: IconKind; name: string; octet: number };

type Verdict = { found: boolean; text: string };

const lan = '192.168.20';

const remoteLan = '192.168.50';

const switchOctet = 22;

const modes: { id: Mode; label: string }[] = [
  { id: 'broadcast', label: 'Broadcast Discovery' },
  { id: 'unicast', label: 'With Unicast' },
];

const prefixes: { id: Prefix; label: string }[] = [
  { id: 24, label: '/24' },
  { id: 28, label: '/28' },
];

const ps5Spots: { id: Ps5Spot; label: string }[] = [
  { id: 'inside', label: '.25' },
  { id: 'outside', label: '.50' },
  { id: 'remote', label: 'Another subnet' },
];

const unicastEntries: { id: UnicastEntry; label: string }[] = [
  { id: 'none', label: 'None' },
  { id: 'single', label: `${remoteLan}.99/32` },
  { id: 'subnet', label: `${remoteLan}.0/24` },
];

const remoteSpots: { id: RemoteSpot; label: string }[] = [
  { id: 99, label: '.99' },
  { id: 120, label: '.120' },
];

class Subnet {
  readonly prefix: Prefix;

  constructor(prefix: Prefix) {
    this.prefix = prefix;
  }

  private get mask() {
    return this.prefix === 24 ? 0x00 : 0xf0;
  }

  get network() {
    return switchOctet & this.mask;
  }

  get broadcast() {
    return this.network | (~this.mask & 0xff);
  }

  get first() {
    return this.network + 1;
  }

  get last() {
    return this.broadcast - 1;
  }

  contains(octet: number) {
    return octet >= this.first && octet <= this.last;
  }
}

class Sweep {
  readonly entry: UnicastEntry;

  constructor(entry: UnicastEntry) {
    this.entry = entry;
  }

  get addresses() {
    if (this.entry === 'none') return 0;
    return this.entry === 'single' ? 1 : 254;
  }

  get batches() {
    return Math.ceil(this.addresses / 64);
  }

  probes(octet: number) {
    if (this.entry === 'none') return false;
    return this.entry === 'subnet' || octet === 99;
  }
}

function Choice<T extends string | number>({
  label,
  options,
  value,
  onChange,
}: {
  label: string;
  options: { id: T; label: string }[];
  value: T;
  onChange: (value: T) => void;
}) {
  const id = useId();
  return (
    <div className="flex min-w-0 flex-col gap-1.5">
      <span id={id} className="text-sm font-medium text-fd-foreground">
        {label}
      </span>
      <div role="radiogroup" aria-labelledby={id} className="flex gap-0.5 rounded-lg bg-fd-secondary p-0.5">
        {options.map((option) => {
          const active = option.id === value;
          return (
            <button
              key={option.id}
              type="button"
              role="radio"
              aria-checked={active}
              onClick={() => onChange(option.id)}
              className={`flex-1 whitespace-nowrap rounded-md px-2 py-1 text-sm transition-colors ${
                active ? 'bg-fd-background text-fd-foreground shadow-sm' : 'text-fd-muted-foreground hover:text-fd-foreground'
              }`}
            >
              {option.label}
            </button>
          );
        })}
      </div>
    </div>
  );
}

function Mark({ x, y }: { x: number; y: number }) {
  return (
    <g className={strokeTone.red} strokeWidth={1.8} strokeLinecap="round">
      <line x1={x - 4} y1={y - 4} x2={x + 4} y2={y + 4} />
      <line x1={x + 4} y1={y - 4} x2={x - 4} y2={y + 4} />
    </g>
  );
}

function Stat({ label, value, note }: { label: string; value: string; note?: string }) {
  return (
    <div className="flex min-w-0 flex-col gap-0.5 rounded-lg border border-fd-border bg-fd-background/50 p-3">
      <span className="text-xs text-fd-muted-foreground">{label}</span>
      <span className="font-mono text-sm text-fd-foreground">{value}</span>
      {note && <span className="text-xs text-fd-muted-foreground">{note}</span>}
    </div>
  );
}

function Outcome({ verdict, note, children }: { verdict: Verdict; note: string; children: ReactNode }) {
  const tone = verdict.found ? 'green' : 'red';
  return (
    <>
      {children}
      <div className="mx-auto flex w-full max-w-xl flex-col items-center gap-3 rounded-lg border border-fd-border bg-fd-background/50 p-5 text-center">
        <span className={`inline-flex items-center gap-1.5 rounded-full border px-3 py-1 text-base font-semibold ${badgeTone[tone]}`}>
          <span className={`size-2 rounded-full ${dotTone[tone]}`} />
          {verdict.found ? 'Found by auto-discovery' : 'Not found by auto-discovery'}
        </span>
        <p className="m-0 text-sm text-fd-muted-foreground">{verdict.text}</p>
      </div>
      <p className="m-0 text-xs text-fd-muted-foreground">{note}</p>
    </>
  );
}

function broadcastVerdict(spot: Ps5Spot, subnet: Subnet): Verdict {
  const range = `.${subnet.first} to .${subnet.last}`;
  if (spot === 'remote') {
    return {
      found: false,
      text: `Routers don’t forward broadcasts, so it never leaves ${lan}.x. Add ${remoteLan}.0/24 under Unicast in Networks, or use Manual entry.`,
    };
  }
  const octet = spot === 'inside' ? 25 : 50;
  if (subnet.contains(octet)) {
    return { found: true, text: `.${octet} is inside ${range}, so the PS5 hears the broadcast and answers.` };
  }
  return {
    found: false,
    text: `.${octet} is outside ${range}. The broadcast reaches it on the wire, but it’s addressed to another range, so the PS5 ignores it. Add it with Manual entry, or add its subnet under Unicast.`,
  };
}

function unicastVerdict(sweep: Sweep, ps5: RemoteSpot): Verdict {
  if (sweep.entry === 'none') {
    return {
      found: false,
      text: `With no Unicast entry, nothing is sent to ${remoteLan}.x, and the broadcast stops at the router.`,
    };
  }
  if (sweep.probes(ps5)) {
    return {
      found: true,
      text: `${remoteLan}.${ps5} is covered by the entry, so the Switch sends it a search directly. The router passes it on and the PS5 answers.`,
    };
  }
  return {
    found: false,
    text: `The entry only covers .99, and the PS5 is now at .${ps5}, so nothing is sent to it. Add the whole ${remoteLan}.0/24, or reserve the PS5’s address in your router.`,
  };
}

function BroadcastView() {
  const [prefix, setPrefix] = useState<Prefix>(28);
  const [spot, setSpot] = useState<Ps5Spot>('inside');
  const subnet = new Subnet(prefix);
  const verdict = broadcastVerdict(spot, subnet);

  const others: Host[] = [
    { kind: 'phone', name: 'Phone', octet: 19 },
    { kind: 'laptop', name: 'Laptop', octet: 40 },
    { kind: 'tv', name: 'TV', octet: 120 },
  ];
  const ps5: Host[] = spot === 'remote' ? [] : [{ kind: 'ps5', name: 'PS5', octet: spot === 'inside' ? 25 : 50 }];
  const hosts = [...others, ...ps5].sort((a, b) => a.octet - b.octet);

  const slot = (i: number) => 60 + i * (hosts.length === 4 ? 125 : 160);
  const origin = [250, 62] as const;

  return (
    <Outcome
      verdict={verdict}
      note={`Every device on ${lan}.x is shown with the same mask as the Switch. A device with a different mask treats the broadcast as addressed to another range and ignores it.`}
    >
      <div className="grid gap-3 sm:grid-cols-2">
        <Choice label="Switch’s subnet" options={prefixes} value={prefix} onChange={setPrefix} />
        <Choice label="Where the PS5 is" options={ps5Spots} value={spot} onChange={setSpot} />
      </div>

      <svg
        key={`${prefix}-${spot}`}
        viewBox="0 0 720 246"
        className="w-full"
        role="img"
        aria-label={`The Switch at ${lan}.${switchOctet}/${prefix} broadcasts to ${lan}.${subnet.broadcast}. ${verdict.text}`}
      >
        <Icon kind="switch" cx={origin[0]} y={8} size={44} />
        <Label x={284} y={20} anchor="start" size={14}>
          Switch
        </Label>
        <Label x={284} y={38} anchor="start" size={12.5} mono tone="blue">
          {`${lan}.${switchOctet}/${prefix}`}
        </Label>
        <Label x={470} y={20} anchor="start" size={12.5}>
          sends to
        </Label>
        <Label x={470} y={38} anchor="start" size={12.5} mono tone="blue">
          {`${lan}.${subnet.broadcast}`}
        </Label>

        {hosts.map((host, i) => {
          const hears = subnet.contains(host.octet);
          const x = slot(i);
          return (
            <g key={host.name}>
              <Arrow from={[origin[0], origin[1]]} to={[x, hears ? 138 : 128]} tone={hears ? 'green' : 'red'} flow={hears} broken={!hears} />
              {!hears && <Mark x={x} y={137} />}
              <g className="transition-opacity duration-500" opacity={hears ? 1 : 0.55}>
                <Icon kind={host.kind} cx={x} y={146} size={36} />
                <Label x={x} y={198} size={14}>
                  {host.name}
                </Label>
                <Label x={x} y={216} size={12} mono tone={hears ? 'green' : 'red'}>
                  {`${lan}.${host.octet}`}
                </Label>
                <Label x={x} y={234} size={12} tone={hears ? 'green' : 'red'}>
                  {hears ? 'hears it' : 'ignores it'}
                </Label>
              </g>
            </g>
          );
        })}

        <Arrow from={[origin[0], origin[1]]} to={[562, 128]} tone="red" broken />
        <Mark x={570} y={137} />
        <Icon kind="router" cx={580} y={146} size={36} />
        <Label x={580} y={198} size={14}>
          Router
        </Label>
        <Label x={580} y={216} size={12} tone="red">
          doesn’t forward it
        </Label>
        {spot === 'remote' && (
          <>
            <Wire from={[602, 164]} to={[632, 164]} />
            <Icon kind="ps5" cx={662} y={146} size={36} />
            <Label x={662} y={198} size={14}>
              PS5
            </Label>
            <Label x={662} y={234} size={11.5} mono tone="red">
              {`${remoteLan}.99`}
            </Label>
          </>
        )}
      </svg>

      <div className="grid gap-3 sm:grid-cols-3">
        <Stat label="Switch’s subnet" value={`${lan}.${subnet.network}/${subnet.prefix}`} />
        <Stat label="Broadcast sent to" value={`${lan}.${subnet.broadcast}`} note="ports 987 (PS4) and 9302 (PS5)" />
        <Stat label="Who hears it" value={`.${subnet.first} to .${subnet.last}`} />
      </div>
    </Outcome>
  );
}

function UnicastView() {
  const [entry, setEntry] = useState<UnicastEntry>('single');
  const [ps5, setPs5] = useState<RemoteSpot>(99);
  const sweep = new Sweep(entry);
  const verdict = unicastVerdict(sweep, ps5);

  const hosts: Host[] = [
    { kind: 'server', name: 'NAS', octet: 10 },
    { kind: 'ps5', name: 'PS5', octet: ps5 },
    { kind: 'laptop', name: 'Laptop', octet: 150 },
  ];
  hosts.sort((a, b) => a.octet - b.octet);

  const rowTop = (i: number) => 46 + i * 66;
  const router = [236, 118] as const;

  return (
    <Outcome
      verdict={verdict}
      note={`Assumes your router routes between ${lan}.x and ${remoteLan}.x and doesn’t block UDP 987 and 9302 between them. Guest networks and isolated VLANs often do. Entries for the Switch’s own subnet are skipped, since broadcast already covers it.`}
    >
      <div className="grid gap-3 sm:grid-cols-[minmax(0,3fr)_minmax(0,2fr)]">
        <Choice label="Unicast entry in Networks" options={unicastEntries} value={entry} onChange={setEntry} />
        <Choice label="Where the PS5 is" options={remoteSpots} value={ps5} onChange={setPs5} />
      </div>

      <svg
        key={`${entry}-${ps5}`}
        viewBox="0 0 720 246"
        className="w-full"
        role="img"
        aria-label={`The Switch at ${lan}.${switchOctet} sends searches to ${sweep.addresses} addresses on ${remoteLan}.x. ${verdict.text}`}
      >
        <Icon kind="switch" cx={70} y={92} size={44} />
        <Label x={70} y={156} size={14}>
          Switch
        </Label>
        <Label x={70} y={174} size={12} mono tone="blue">
          {`${lan}.${switchOctet}`}
        </Label>

        {sweep.addresses > 0 ? (
          <Arrow from={[98, 114]} to={[210, 114]} tone="blue" flow />
        ) : (
          <>
            <Arrow from={[98, 114]} to={[200, 114]} tone="red" broken />
            <Mark x={206} y={114} />
          </>
        )}

        <Icon kind="router" cx={router[0]} y={96} size={40} />
        <Label x={router[0]} y={156} size={14}>
          Router
        </Label>
        <Label x={router[0]} y={174} size={12} tone={sweep.addresses > 0 ? 'green' : 'plain'}>
          {sweep.addresses > 0 ? 'routes it' : 'nothing to route'}
        </Label>

        <rect x={318} y={6} width={396} height={234} rx={10} strokeWidth={1} strokeDasharray="4 4" className="fill-none stroke-fd-border" />
        <Label x={334} y={22} anchor="start" size={12} mono>
          {`${remoteLan}.0/24`}
        </Label>

        {hosts.map((host, i) => {
          const top = rowTop(i);
          const probed = sweep.probes(host.octet);
          const answers = probed && host.kind === 'ps5';
          const status = answers ? 'answers' : probed ? 'probed, not a console' : 'not probed';
          const tone = answers ? 'green' : probed ? 'blue' : 'plain';
          return (
            <g key={host.name}>
              {probed && <Arrow from={[router[0] + 24, router[1]]} to={[352, top + 17]} tone={answers ? 'green' : 'blue'} flow />}
              <g className="transition-opacity duration-500" opacity={probed ? 1 : 0.45}>
                <Icon kind={host.kind} cx={378} y={top} size={34} />
                <Label x={412} y={top + 9} anchor="start" size={14}>
                  {host.name}
                </Label>
                <Label x={412} y={top + 27} anchor="start" size={12} mono>
                  {`${remoteLan}.${host.octet}`}
                </Label>
                <Label x={700} y={top + 17} anchor="end" size={12} tone={tone}>
                  {status}
                </Label>
              </g>
            </g>
          );
        })}
      </svg>

      <div className="grid gap-3 sm:grid-cols-3">
        <Stat label="Addresses searched" value={String(sweep.addresses)} note="each gets the PS4 and PS5 search" />
        <Stat
          label="One sweep"
          value={sweep.addresses === 0 ? 'none' : sweep.batches === 1 ? 'one batch' : `${sweep.batches} batches of 64`}
          note={sweep.addresses === 0 ? undefined : '200 ms apart, then a 15 s pause before the next sweep'}
        />
        <Stat label="Ports" value="987, 9302" note="PS4 and PS5" />
      </div>
    </Outcome>
  );
}

export function DiscoveryDiagram({ defaultMode = 'broadcast' }: { defaultMode?: Mode }) {
  const [mode, setMode] = useState<Mode>(defaultMode);
  return (
    <figure className="not-prose my-6 flex flex-col gap-5 rounded-xl border border-fd-border bg-fd-card p-5">
      <Section
        title="How auto-discovery works"
        aside={
          <div role="tablist" className="flex gap-0.5 rounded-lg bg-fd-secondary p-0.5">
            {modes.map((entry) => {
              const active = entry.id === mode;
              return (
                <button
                  key={entry.id}
                  type="button"
                  role="tab"
                  aria-selected={active}
                  onClick={() => setMode(entry.id)}
                  className={`whitespace-nowrap rounded-md px-3 py-1 text-sm transition-colors ${
                    active ? 'bg-fd-background text-fd-foreground shadow-sm' : 'text-fd-muted-foreground hover:text-fd-foreground'
                  }`}
                >
                  {entry.label}
                </button>
              );
            })}
          </div>
        }
      >
        {mode === 'broadcast' ? <BroadcastView /> : <UnicastView />}
      </Section>
    </figure>
  );
}
