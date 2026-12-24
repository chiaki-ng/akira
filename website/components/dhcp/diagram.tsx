'use client';

import { useEffect, useState, useSyncExternalStore } from 'react';
import { Icon, Label, Section, badgeTone, dotTone, fillTone, textTone, type Point, type Tone } from '@/components/hole-punch/primitives';

type Actor = 'ps5' | 'phone';

type Message = { actor: Actor; fromRouter: boolean; text: string; tone: Tone };

type LeaseState = 'active' | 'expired' | 'reserved';

type Lease = { device: string; address: string; state: LeaseState; left: string };

type Frame = {
  title: string;
  detail: string;
  message?: Message;
  ps5Online: boolean;
  ps5Address: string | null;
  phoneOnline: boolean;
  phoneAddress: string | null;
  leases: Lease[];
};

const subnet = '192.168.1';

function timeline(reserved: boolean): Frame[] {
  const first = reserved ? '.50' : '.23';
  const last = reserved ? '.50' : '.41';
  const ask = (actor: Actor, text = 'Can I have an address?'): Message => ({ actor, fromRouter: false, text, tone: 'blue' });
  const give = (actor: Actor, text: string): Message => ({ actor, fromRouter: true, text, tone: 'green' });
  const ps5Lease = (state: LeaseState, left: string, address = first): Lease => ({ device: 'PS5', address, state, left });
  const phoneLease: Lease = { device: 'Phone', address: '.23', state: 'active', left: '24 h' };
  const held = reserved ? 'reserved' : 'active';
  const base = { ps5Online: true, ps5Address: first, phoneOnline: false, phoneAddress: null };

  return [
    {
      ...base,
      title: 'The PS5 joins the network',
      detail: 'It has no address yet, so it asks the router for one.',
      message: ask('ps5'),
      ps5Address: null,
      leases: [],
    },
    {
      ...base,
      title: `The router gives it ${first}`,
      detail: reserved
        ? 'The router has .50 reserved for this PS5’s MAC address, so that’s what it hands out.'
        : 'The router picks a free address and lends it as a lease: the PS5 can use .23 for 24 hours.',
      message: give('ps5', `Use ${first} for 24 h`),
      leases: [ps5Lease(held, '24 h')],
    },
    {
      ...base,
      title: '12 hours later, the PS5 renews',
      detail: `A device that’s still on asks to keep its address before the lease runs out.`,
      message: ask('ps5', `Can I keep ${first}?`),
      leases: [ps5Lease(held, '12 h')],
    },
    {
      ...base,
      title: 'The lease starts over',
      detail: `The router says yes and the 24 hours start again. As long as the PS5 stays connected, it keeps ${first}.`,
      message: give('ps5', `Keep ${first} for 24 h`),
      leases: [ps5Lease(held, '24 h')],
    },
    {
      ...base,
      title: 'The PS5 is off for two days',
      detail: reserved
        ? 'Nobody renews the lease and it runs out, but .50 stays reserved for the PS5.'
        : 'Nobody renews the lease, so it runs out and .23 is free for anyone again.',
      ps5Online: false,
      ps5Address: null,
      leases: [ps5Lease(reserved ? 'reserved' : 'expired', 'expired')],
    },
    {
      ...base,
      title: 'A phone joins',
      detail: 'The phone asks for an address and gets a free one, .23.',
      message: give('phone', 'Use .23 for 24 h'),
      ps5Online: false,
      ps5Address: null,
      phoneOnline: true,
      phoneAddress: '.23',
      leases: [ps5Lease(reserved ? 'reserved' : 'expired', 'expired'), phoneLease],
    },
    {
      ...base,
      title: 'The PS5 comes back',
      detail: 'It asks for an address again.',
      message: ask('ps5'),
      ps5Address: null,
      phoneOnline: true,
      phoneAddress: '.23',
      leases: [ps5Lease(reserved ? 'reserved' : 'expired', 'expired'), phoneLease],
    },
    {
      ...base,
      title: reserved ? 'It gets .50 again' : 'It gets a different address',
      detail: reserved
        ? 'The address is reserved for this PS5, so it gets .50 back.'
        : '.23 belongs to the phone now, so the PS5 gets whatever is free, .41.',
      message: give('ps5', `Use ${last} for 24 h`),
      ps5Address: last,
      phoneOnline: true,
      phoneAddress: '.23',
      leases: [ps5Lease(held, '24 h', last), phoneLease],
    },
  ];
}

const leaseTone: Record<LeaseState, Tone> = { active: 'green', expired: 'plain', reserved: 'blue' };

const leaseLabel: Record<LeaseState, string> = { active: 'leased', expired: 'expired', reserved: 'reserved' };

const lanes: Record<Actor, { from: Point; to: Point; label: Point }> = {
  ps5: { from: [130, 46], to: [408, 82], label: [270, 40] },
  phone: { from: [130, 146], to: [408, 108], label: [270, 152] },
};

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

function Packet({ message, still }: { message: Message; still: boolean }) {
  const lane = lanes[message.actor];
  const [start, end] = message.fromRouter ? [lane.to, lane.from] : [lane.from, lane.to];
  if (still) return <circle cx={end[0]} cy={end[1]} r={5} className={fillTone[message.tone]} />;
  return (
    <circle cx={start[0]} cy={start[1]} r={5} opacity={0} className={fillTone[message.tone]}>
      <animate attributeName="cx" values={`${start[0]};${end[0]};${end[0]}`} keyTimes="0;0.6;1" dur="1.8s" repeatCount="indefinite" />
      <animate attributeName="cy" values={`${start[1]};${end[1]};${end[1]}`} keyTimes="0;0.6;1" dur="1.8s" repeatCount="indefinite" />
      <animate attributeName="opacity" values="0;1;1;0;0" keyTimes="0;0.08;0.6;0.75;1" dur="1.8s" repeatCount="indefinite" />
    </circle>
  );
}

function Lane({ actor, active }: { actor: Actor; active: boolean }) {
  const lane = lanes[actor];
  return (
    <line
      x1={lane.from[0]}
      y1={lane.from[1]}
      x2={lane.to[0]}
      y2={lane.to[1]}
      strokeWidth={2}
      strokeLinecap="round"
      className="stroke-fd-muted-foreground transition-opacity duration-500"
      opacity={active ? 0.9 : 0.35}
    />
  );
}

function Endpoint({ actor, online, address, y }: { actor: Actor; online: boolean; address: string | null; y: number }) {
  return (
    <g className="transition-opacity duration-500" opacity={online ? 1 : 0.3}>
      <Icon kind={actor} cx={90} y={y} size={48} />
      <Label x={90} y={y + 64} size={14}>
        {actor === 'ps5' ? 'PS5' : 'Phone'}
      </Label>
      <Label x={90} y={y + 82} size={13} mono tone={address ? 'green' : 'plain'}>
        {online ? (address ? `${subnet}${address}` : 'no address') : 'off'}
      </Label>
    </g>
  );
}

function LeaseTable({ leases }: { leases: Lease[] }) {
  return (
    <div className="flex flex-col gap-2 rounded-lg border border-fd-border bg-fd-background/50 p-4">
      <span className="text-sm font-semibold text-fd-foreground">Router’s lease table</span>
      {leases.length === 0 ? (
        <span className="text-sm text-fd-muted-foreground">Empty</span>
      ) : (
        <ul className="m-0 flex list-none flex-col gap-2 p-0">
          {leases.map((lease) => (
            <li key={lease.device} className="m-0 flex flex-col gap-1 border-b border-fd-border/50 p-0 pb-2 last:border-0 last:pb-0">
              <span className="flex items-center justify-between gap-2">
                <span className="text-sm text-fd-foreground">{lease.device}</span>
                <span className={`rounded-full border px-2 py-0.5 text-xs ${badgeTone[leaseTone[lease.state]]}`}>
                  {leaseLabel[lease.state]} · {lease.left}
                </span>
              </span>
              <span className="font-mono text-xs text-fd-muted-foreground">{`${subnet}${lease.address}`}</span>
            </li>
          ))}
        </ul>
      )}
    </div>
  );
}

function PortForward({ frame, target }: { frame: Frame; target: string }) {
  const holder = frame.leases.find((lease) => lease.address === target && lease.state !== 'expired');
  const status: { tone: Tone; text: string } = !holder
    ? { tone: 'amber', text: 'Nobody has this address' }
    : holder.device === 'Phone'
      ? { tone: 'red', text: 'Reaches the phone instead' }
      : frame.ps5Online
        ? { tone: 'green', text: 'Reaches the PS5' }
        : { tone: 'plain', text: 'Reserved, PS5 is off' };
  return (
    <div className="flex flex-col gap-2 rounded-lg border border-fd-border bg-fd-background/50 p-4">
      <span className="text-sm font-semibold text-fd-foreground">Your port forward</span>
      <span className="flex flex-col gap-0.5">
        <span className="text-xs text-fd-muted-foreground">Remote Play ports forward to</span>
        <span className="font-mono text-sm text-fd-foreground">{`${subnet}${target}`}</span>
      </span>
      <span className={`inline-flex items-center gap-1.5 text-sm ${textTone[status.tone]}`}>
        <span className={`size-1.5 rounded-full ${dotTone[status.tone]}`} />
        {status.text}
      </span>
    </div>
  );
}

export function DhcpDiagram() {
  const [reserved, setReserved] = useState(false);
  const [index, setIndex] = useState(0);
  const reducedMotion = useReducedMotion();
  const [playing, setPlaying] = useState(true);
  const frames = timeline(reserved);
  const step = Math.min(index, frames.length - 1);
  const frame = frames[step];
  const running = playing && !reducedMotion;

  useEffect(() => {
    if (!running) return;
    const timer = window.setTimeout(() => setIndex((current) => (current + 1) % frames.length), 3600);
    return () => window.clearTimeout(timer);
  }, [running, step, frames.length]);

  const toggleReserved = (value: boolean) => {
    setReserved(value);
    setIndex(0);
  };
  const go = (delta: number) => {
    setPlaying(false);
    setIndex((current) => (Math.min(current, frames.length - 1) + delta + frames.length) % frames.length);
  };

  return (
    <figure className="not-prose my-6 flex flex-col gap-5 rounded-xl border border-fd-border bg-fd-card p-5">
      <Section
        title="How DHCP hands out addresses"
        aside={
          <label className="flex cursor-pointer items-center gap-2 text-sm text-fd-muted-foreground">
            <input
              type="checkbox"
              checked={reserved}
              onChange={(event) => toggleReserved(event.target.checked)}
              className="size-4 accent-[#2f6bff]"
            />
            Reserve <code className="text-xs">.50</code> for the PS5
          </label>
        }
      >
        <div className="grid items-center gap-4 md:grid-cols-[minmax(0,1fr)_15rem]">
          <svg viewBox="0 0 520 216" className="w-full" role="img" aria-label={`${frame.title}. ${frame.detail}`}>
            <Lane actor="ps5" active={frame.message?.actor === 'ps5'} />
            <Lane actor="phone" active={frame.message?.actor === 'phone'} />
            {frame.message && (
              <g key={`${reserved}-${step}`}>
                <Packet message={frame.message} still={reducedMotion} />
                <Label x={lanes[frame.message.actor].label[0]} y={lanes[frame.message.actor].label[1]} mono size={14} tone={frame.message.tone}>
                  {frame.message.text}
                </Label>
              </g>
            )}
            <Endpoint actor="ps5" online={frame.ps5Online} address={frame.ps5Address} y={14} />
            <Endpoint actor="phone" online={frame.phoneOnline} address={frame.phoneAddress} y={114} />
            <Icon kind="router" cx={458} y={66} size={56} />
            <Label x={458} y={138} size={14}>
              Router
            </Label>
            <Label x={458} y={156} size={13}>
              DHCP server
            </Label>
          </svg>
          <div className="flex flex-col gap-3">
            {step > 0 && <PortForward frame={frame} target={reserved ? '.50' : '.23'} />}
            <LeaseTable leases={frame.leases} />
          </div>
        </div>

        <div className="flex flex-col gap-1.5 rounded-lg border border-fd-border bg-fd-background/50 p-4">
          <div className="flex items-baseline justify-between gap-3">
            <span className="text-base font-semibold text-fd-foreground">{frame.title}</span>
            <span className="shrink-0 font-mono text-xs text-fd-muted-foreground">
              {step + 1} / {frames.length}
            </span>
          </div>
          <p className="m-0 text-sm text-fd-muted-foreground">{frame.detail}</p>
        </div>

        <div className="flex items-center justify-center gap-3">
          <button
            type="button"
            onClick={() => go(-1)}
            className="rounded-md border border-fd-border px-3 py-1 text-sm text-fd-foreground hover:bg-fd-secondary"
          >
            Back
          </button>
          <button
            type="button"
            onClick={() => setPlaying((value) => !value)}
            disabled={reducedMotion}
            className="rounded-md border border-fd-border px-3 py-1 text-sm text-fd-foreground hover:bg-fd-secondary disabled:opacity-50"
          >
            {running ? 'Pause' : 'Play'}
          </button>
          <button
            type="button"
            onClick={() => go(1)}
            className="rounded-md border border-fd-border px-3 py-1 text-sm text-fd-foreground hover:bg-fd-secondary"
          >
            Next
          </button>
          <div className="ms-2 flex gap-1.5" aria-hidden>
            {frames.map((entry, i) => (
              <span key={entry.title} className={`size-1.5 rounded-full ${i === step ? dotTone.blue : 'bg-fd-border'}`} />
            ))}
          </div>
        </div>

      </Section>
    </figure>
  );
}
