import {legacySkinNames} from './skins.ts';

/** Resolve the requested preference, not the skin applied by the module.
 * Cost: each preference read; at most one comparison per available name. */
export function currentSkin(stored: unknown, names: readonly string[] = legacySkinNames): string {
  return typeof stored === 'string' && names.includes(stored) ? stored : names[0];
}
