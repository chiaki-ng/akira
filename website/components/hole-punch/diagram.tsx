import { Arrow, Icon, Label, Section, Unknown, Wire, strokeTone } from './primitives';
import { NatSimulator } from './simulator';

function Offer({ title, rows, align }: { title: string; rows: { key: string; value: string }[]; align: 'start' | 'end' }) {
  return (
    <div className={`flex flex-col gap-1 ${align === 'end' ? 'items-end' : ''}`}>
      <span className="text-sm font-medium text-fd-foreground">{title}</span>
      <dl className="m-0 grid grid-cols-[auto_auto] gap-x-3 gap-y-0.5 font-mono text-xs">
        {rows.map((row) => (
          <div key={row.key} className="contents">
            <dt className="text-fd-muted-foreground">{row.key}</dt>
            <dd className="m-0 text-fd-foreground">{row.value}</dd>
          </div>
        ))}
      </dl>
    </div>
  );
}

function Overview() {
  return (
    <Section title="How it connects">
      <svg viewBox="0 0 720 232" className="w-full" role="img" aria-label="Switch and PS5 trade offers through PSN, then probe each other directly">
        <Icon kind="server" cx={60} y={8} />
        <Label x={60} y={64} size={14.5} tone="plain">STUN</Label>
        <Arrow from={[60, 90]} to={[60, 146]} tone="blue" flow both />
        <Label x={68} y={118} anchor="start" tone="blue" mono size={13}>ip:port</Label>

        <Icon kind="server" cx={360} y={8} />
        <Label x={360} y={64} size={14.5}>PSN</Label>
        <Arrow from={[88, 150]} to={[332, 58]} tone="blue" flow both />
        <Arrow from={[388, 58]} to={[632, 150]} tone="blue" flow both />
        <Label x={360} y={100} tone="blue">1 · trade offers</Label>

        <Unknown x={605} y={16} w={110} label="public IP ?" />
        <line x1={660} y1={46} x2={660} y2={148} strokeWidth={1} strokeDasharray="3 3" className={strokeTone.amber} />

        <Icon kind="switch" cx={60} y={150} />
        <Wire from={[84, 178]} to={[164, 178]} />
        <Icon kind="router" cx={182} y={150} />
        <Arrow from={[212, 172]} to={[508, 172]} tone="green" flow />
        <Arrow from={[508, 185]} to={[212, 185]} tone="green" flow />
        <Label x={360} y={158} tone="green">2 · probe each other directly</Label>
        <Icon kind="router" cx={538} y={150} />
        <Wire from={[556, 178]} to={[632, 178]} />
        <Icon kind="ps5" cx={660} y={150} />

        <Label x={60} y={206} size={14.5}>Switch</Label>
        <Label x={182} y={206} size={14.5}>NAT</Label>
        <Label x={360} y={206} size={12.5}>internet</Label>
        <Label x={538} y={206} size={14.5}>NAT</Label>
        <Label x={660} y={206} size={14.5}>PS5</Label>
        <Label x={182} y={222} mono size={12.5}>:offered port</Label>
        <Label x={538} y={222} mono size={12.5}>:9303 or derived</Label>
      </svg>
      <div className="flex justify-between gap-6">
        <Offer
          title="Client offers"
          align="start"
          rows={[
            { key: 'STUN', value: 'public:seen or guessed' },
            { key: 'STATIC', value: 'public:port' },
            { key: 'LOCAL', value: 'lan:port' },
          ]}
        />
        <Offer
          title="PS5 offers"
          align="end"
          rows={[
            { key: 'STATIC', value: 'public:9303' },
            { key: 'LOCAL', value: 'lan:9303' },
            { key: 'STUN', value: 'none' },
          ]}
        />
      </div>
    </Section>
  );
}

export function HolePunchDiagram() {
  return (
    <figure className="not-prose my-6 flex flex-col gap-8 rounded-xl border border-fd-border bg-fd-card p-5">
      <Overview />
      <NatSimulator />
      <figcaption className="m-0 text-sm text-fd-muted-foreground">Even more ways to break NAT hole punching not listed…</figcaption>
    </figure>
  );
}
