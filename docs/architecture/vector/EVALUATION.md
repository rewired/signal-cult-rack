# Evaluation

Resolve a VEC edge to a producer and outlet using the Rack cable graph or recorded offline links.
Check type and producer lifetime before use. Report disconnected, incompatible, cyclic and exhausted
inputs separately. Reject same-frame recursion. A future history node must read a completed earlier frame.

Evaluate on demand. Memoize by producer, outlet, graph revision, upstream revisions, parameter state,
project format, capture epoch and project sample or frame. Share a result across consumers. A preview
must never advance recorder history. Reset or seek invalidates time-dependent state. Test identical
output at a fixed capture time with different preview rates and consumer orders.

The engine thread only consumes prepared numeric state. Never traverse widgets, allocate, lock, load
fonts or wait for graphics in process(). Future clock edges carry sample timestamps. Define overflow
handling before adding event queues. Persist source settings and seeds, never transient GPU handles.

Initial prototype budgets per evaluated scene are 100,000 rows, 1,000,000 path points and 64 hierarchy
levels. Use checked arithmetic before expanding products. Fail the affected outlet with a diagnostic
instead of partially rendering. Revisit these provisional limits after profiling 100 to 100,000 instances.
