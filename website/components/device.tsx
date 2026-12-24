import type { ReactNode } from 'react';

type DeviceKind = 'playstation' | 'pc' | 'switch';

const devices: Record<DeviceKind, { label: string; className: string; icon: ReactNode }> = {
  playstation: {
    label: 'PlayStation',
    className: 'border-[#0070d1]/50 bg-[#0070d1]/8 text-[#0070d1] dark:text-[#4aa3ff]',
    icon: (
      <>
        <rect x="2" y="8" width="20" height="9" rx="4.5" />
        <line x1="7" y1="11" x2="7" y2="14" />
        <line x1="5.5" y1="12.5" x2="8.5" y2="12.5" />
        <circle cx="16.5" cy="11.5" r="1" />
        <circle cx="18.5" cy="13.5" r="1" />
      </>
    ),
  },
  pc: {
    label: 'PC',
    className: 'border-[#2f6bff]/45 bg-[#2f6bff]/8 text-[#2f6bff] dark:text-[#7aa0ff]',
    icon: (
      <>
        <rect x="2" y="4" width="20" height="13" rx="2" />
        <line x1="8" y1="21" x2="16" y2="21" />
        <line x1="12" y1="17" x2="12" y2="21" />
      </>
    ),
  },
  switch: {
    label: 'Switch',
    className: 'border-[#e60012]/45 bg-[#e60012]/8 text-[#e60012] dark:text-[#ff5a68]',
    icon: (
      <>
        <rect x="2" y="5" width="20" height="14" rx="3" />
        <line x1="8" y1="5" x2="8" y2="19" />
        <line x1="16" y1="5" x2="16" y2="19" />
        <circle cx="5.1" cy="12" r="1.25" fill="currentColor" stroke="none" />
        <circle cx="18.9" cy="10.4" r="1" fill="currentColor" stroke="none" />
        <circle cx="18.9" cy="13.6" r="1" fill="currentColor" stroke="none" />
      </>
    ),
  },
};

export function Device({ kind }: { kind: DeviceKind }) {
  const device = devices[kind];
  return (
    <span
      className={`ms-2 inline-flex items-center gap-[0.35em] whitespace-nowrap rounded-full border px-[0.6em] py-[0.15em] align-middle text-[0.72rem] font-bold uppercase leading-[1.4] tracking-[0.04em] ${device.className}`}
    >
      <svg
        viewBox="0 0 24 24"
        fill="none"
        stroke="currentColor"
        strokeWidth="2"
        strokeLinecap="round"
        strokeLinejoin="round"
        aria-hidden="true"
        className="size-[1.05em]"
      >
        {device.icon}
      </svg>
      {device.label}
    </span>
  );
}
