'use client';

import { useId, useState } from 'react';

class AccountId {
  private static readonly largest = (1n << 64n) - 1n;

  private constructor(
    private readonly value: bigint,
    readonly format: 'Decimal' | 'Hex',
  ) {}

  static parse(raw: string): AccountId | null {
    const text = raw.trim().replace(/^accountId\s*:?\s*/i, '').replace(/["',\s]/g, '');
    const format = /^\d{1,20}$/.test(text) ? 'Decimal' : /^(0x)?[0-9a-f]{1,16}$/i.test(text) ? 'Hex' : null;
    if (format === null) return null;
    const value = format === 'Decimal' ? BigInt(text) : BigInt(text.toLowerCase().startsWith('0x') ? text : `0x${text}`);
    if (value === 0n || value > AccountId.largest) return null;
    return new AccountId(value, format);
  }

  base64(): string {
    const bytes = Array.from({ length: 8 }, (_, i) => Number((this.value >> BigInt(8 * i)) & 0xffn));
    return btoa(String.fromCharCode(...bytes));
  }
}

export function AccountIdConverter() {
  const inputId = useId();
  const [input, setInput] = useState('');
  const [copied, setCopied] = useState(false);

  const account = AccountId.parse(input);
  const encoded = account?.base64();

  return (
    <div className="not-prose my-6 rounded-xl border border-fd-border bg-fd-card p-4">
      <label htmlFor={inputId} className="text-sm font-medium text-fd-foreground">
        Paste your account ID
      </label>
      <input
        id={inputId}
        value={input}
        onChange={(event) => {
          setInput(event.target.value);
          setCopied(false);
        }}
        placeholder="962157895908076652"
        spellCheck={false}
        autoComplete="off"
        className="mt-2 w-full rounded-lg border border-fd-border bg-fd-background px-3 py-2 font-mono text-sm text-fd-foreground outline-none focus:border-fd-primary"
      />

      {input.trim() && !encoded && (
        <p className="mt-3 text-sm text-red-400">That doesn&apos;t look like a PSN account ID.</p>
      )}

      {account && encoded && (
        <p className="mt-3 text-xs text-fd-muted-foreground">Detected: {account.format} → Base64</p>
      )}

      {encoded && (
        <div className="mt-2 flex items-center justify-between gap-3 rounded-lg border border-fd-primary/40 bg-fd-primary/10 p-3">
          <code className="font-mono text-xl font-semibold text-fd-foreground">{encoded}</code>
          <button
            type="button"
            onClick={() => {
              void navigator.clipboard.writeText(encoded).then(() => setCopied(true));
            }}
            className="rounded-md border border-fd-border px-2.5 py-1 text-xs font-medium text-fd-foreground transition-colors hover:bg-fd-accent"
          >
            {copied ? 'Copied' : 'Copy'}
          </button>
        </div>
      )}
    </div>
  );
}
