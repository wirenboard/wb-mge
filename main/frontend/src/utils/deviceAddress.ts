// The address of this page once the device has taken a new hostname, or null when the page was not
// opened by the old one. The device answers only to its current names (421 to any other), so a page
// opened as <old> or <old>.local has to move to the new name; one opened by an IP address or an
// allowed name stays where it is.
export const addressAfterRename = (href: string, oldHostname: string, newHostname: string): string | null => {
  const old = oldHostname.toLowerCase();
  if ((old === '') || (old === newHostname.toLowerCase())) {
    return null;
  }
  const url = new URL(href);
  const host = url.hostname.toLowerCase();
  if (host === old) {
    url.hostname = newHostname;
    return url.toString();
  }
  if (host === `${old}.local`) {
    url.hostname = `${newHostname}.local`;
    return url.toString();
  }
  return null;
};
