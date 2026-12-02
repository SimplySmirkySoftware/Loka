import type {FilePreview} from './build.ts';
import {createMailbox} from './mailbox.ts';

type Origin = Readonly<{kind: 'PICKER'} | {kind: 'FILE_BUILD'; destination: FilePreview}>;
type Request = Readonly<{folderKey: string; id: string; origin: Origin; done(): void}>;
type Pending = Request & Readonly<{fileAtPost?: WeakRef<FilePreview>}>;
type Event = Readonly<{kind: 'LOAD'; key: string; id?: string} | {kind: 'ADMIT'; file: FilePreview}
  | {kind: 'REQUEST'; request: Request} | {kind: 'COMMITTED'}
  | {kind: 'REJECTED'; error: unknown; key: string; previous: string | undefined}
  | {kind: 'NEXT'} | {kind: 'DISPOSE'}>;

type Ports = Readonly<{
  storage: {get<T>(key: string): T | undefined; update(key: string, value: string | undefined): PromiseLike<void>};
  committed(origin: Origin): void;
  failed(origin: Origin, error: unknown): void;
  fault(error: unknown): void;
}>;

/** Cost: first folder read or write attempt formats one Memento key. */
const storageKey = (folderKey: string) => 'loka.preview.example:' + folderKey;

/** Selection owns one activation's committed example identities and serial preference writes.
 * Cost: once per activation; storage is loaded lazily per folder. */
export function createSelection(ports: Ports) {
  return new class Selection {
    private readonly committed = new Map<string, string | undefined>();
    private pending: Pending[] | undefined = []; // Head owns the in-flight write; undefined is disposed.
    private latestFile?: WeakRef<FilePreview>;
    private readonly mailbox = createMailbox<Event>(event => this.handle(event), () => this.close());

    /** Cost: Build, replacement or request once; one map lookup and one storage read on first use. */
    read(folderKey: string): string | undefined {
      if (!this.pending || this.committed.has(folderKey)) return this.committed.get(folderKey);
      const id = ports.storage.get<string>(storageKey(folderKey));
      this.mailbox.post({kind: 'LOAD', key: folderKey, id});
      return id;
    }
    /** Cost: each admitted file command posts one destination identity, without retaining its catalog row. */
    admit(file: FilePreview): void { this.mailbox.post({kind: 'ADMIT', file}); }
    /** Cost: picker or successful file build once; seed one folder and enqueue one command completion. */
    request(folderKey: string, id: string, origin: Origin): Promise<void> {
      if (!this.pending) return Promise.resolve();
      return new Promise(done => {
        this.read(folderKey);
        this.mailbox.post({kind: 'REQUEST', request: {folderKey, id, origin, done}});
      });
    }
    /** Cost: shutdown once; release own folder entries and settle each outstanding command. */
    dispose(): void { this.mailbox.post({kind: 'DISPOSE'}); }

    /** Cost: disposal or mailbox fault once; release the same owned rows on either path. */
    private close(): void {
      const pending = this.pending;
      this.pending = undefined;
      this.latestFile = undefined;
      this.committed.clear();
      for (const request of pending ?? []) request.done();
    }
    /** Memento eagerly assigns each key before flushing the whole object.
     * Cost: one compensating write per rejection; a repair fault is reported once. */
    private repair(key: string, previous: string | undefined): void {
      try { void Promise.resolve(ports.storage.update(key, previous)).catch(ports.fault); }
      catch (error) { ports.fault(error); }
    }
    /** Cost: each native write settlement posts once. */
    private settle(event: Event): void {
      try { this.mailbox.post(event); } catch (error) { ports.fault(error); }
    }
    /** Cost: each admission or outcome considers one identity. Drain skips obsolete heads,
     * shifting own remaining rows per removal, and starts at most one request write. */
    private handle(event: Event): void {
      const queue = this.pending;
      if (!queue) {
        if (event.kind === 'REJECTED') this.repair(event.key, event.previous);
        if (event.kind === 'REQUEST') event.request.done();
        return;
      }
      switch (event.kind) {
        case 'LOAD': this.committed.set(event.key, event.id); return;
        case 'ADMIT': this.latestFile = new WeakRef(event.file); return;
        case 'DISPOSE': this.close(); return;
        case 'REQUEST':
          queue.push({...event.request, fileAtPost: this.latestFile});
          if (queue.length > 1) return;
          break;
        case 'COMMITTED': case 'REJECTED': {
          const request = queue[0];
          const {origin} = request;
          try {
            if (event.kind === 'REJECTED') {
              this.repair(event.key, event.previous);
              ports.failed(origin, event.error);
            } else {
              this.committed.set(request.folderKey, request.id);
              if (origin.kind === 'PICKER' && this.latestFile === request.fileAtPost) this.latestFile = undefined;
              if (origin.kind === 'PICKER' || this.latestFile?.deref() === origin.destination)
                ports.committed(origin);
            }
          } catch (error) { ports.failed(origin, error); }
          finally { request.done(); }
          // Admissions and disposal posted by the continuation precede the next write.
          this.mailbox.post({kind: 'NEXT'});
          return;
        }
        case 'NEXT': queue.shift(); break;
      }
      while (queue.length) {
        const {folderKey, id, origin} = queue[0];
        if (origin.kind === 'FILE_BUILD' && this.latestFile?.deref() !== origin.destination) {
          queue.shift()!.done();
          continue;
        }
        const key = storageKey(folderKey), previous = this.committed.get(folderKey);
        try {
          const write = ports.storage.update(key, id);
          Promise.resolve(write).then(() => this.settle({kind: 'COMMITTED'}),
            error => this.settle({kind: 'REJECTED', error, key, previous}));
        } catch (error) { this.mailbox.post({kind: 'REJECTED', error, key, previous}); }
        return;
      }
    }
  }();
}
