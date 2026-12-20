const invite = 'tAMbRuwXDH';

const badge =
  'https://img.shields.io/badge/dynamic/json?url=https%3A%2F%2Fdiscord.com%2Fapi%2Fv10%2Finvites%2FtAMbRuwXDH%3Fwith_counts%3Dtrue&query=%24.approximate_member_count&label=chiaki-ng%20discord&logo=discord&color=5865F2';

export function DiscordBadge() {
  return (
    <a href={`https://discord.gg/${invite}`} className="not-prose inline-block align-middle">
      <img src={badge} alt="chiaki-ng discord" height={20} className="m-0 inline h-5 w-auto" />
    </a>
  );
}
