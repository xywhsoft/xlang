// Staged directly from demo2 by prepare.py. The solver is compiled by
// digital.xl through xlang's same-name C pairing.
#include "../../../build/showcase/circuit/engine/core/lang.c"
#include "../../../build/showcase/circuit/engine/simulation/digital/digital.h"

static Reading sample;
static const char *models[] = {
	"vanilla.io:input", "vanilla.io:probe", "vanilla.logic:not",
	"vanilla.logic:and", "vanilla.logic:or", "vanilla.logic:xor",
	"vanilla.logic:half", "vanilla.sequential:clock", "vanilla.sequential:d"
};
enum { COLS = 5, CELLS = 20, PORTS = 4, TYPES = sizeof models / sizeof *models };



// Map the fixed canvas position to demo2's compact part index.
static int at_cell(int cell)
{
	if (cell < 0 || cell >= CELLS)
		return -1;
	for (int i = 0; i < drafts->count; ++i)
		if (drafts->part[i].y * COLS + drafts->part[i].x == cell)
			return i;
	return -1;
}



// Convert the view's endpoint to a checked solver pin.
static int pin_at(int endpoint)
{
	int i = at_cell(endpoint / PORTS);
	if (endpoint < 0 || i < 0 || endpoint % PORTS >= library[drafts->part[i].type].count)
		return -1;
	return i * PINS + endpoint % PORTS;
}



// Convert a solver pin back to the cell on the current board.
static int endpoint_at(int pin)
{
	const Part *part = &drafts->part[pin / PINS];
	return (part->y * COLS + part->x) * PORTS + pin % PINS;
}







// Require the selected set of real devices and their expected pin layout.
int scope_ready(void)
{
	static const int ins[] = {0,1,1,2,2,2,2,0,2};
	static const int outs[] = {1,0,1,1,1,1,2,1,1};
	for (int n = 0; n < TYPES; ++n)
	{
		int type = model_find(models[n]);
		if (type < 0 || library[type].inputs != ins[n] || library[type].count != ins[n] + outs[n])
			return 0;
	}
	return 1;
}



// Return the palette index, or -1 for a free position.
int scope_kind(int cell)
{
	int i = at_cell(cell);
	if (i >= 0)
		for (int n = 0; n < TYPES; ++n)
			if (drafts->part[i].type == model_find(models[n]))
				return n;
	return -1;
}



// Count incoming or outgoing pins from the registered module metadata.
int scope_count(int cell, int output)
{
	int i = at_cell(cell);
	if (i < 0)
		return 0;
	Device *d = &library[drafts->part[i].type];
	return output ? d->count - d->inputs : d->inputs;
}



// Get a single pin state, preserving X and Z.
int scope_read(int endpoint)
{
	int pin = pin_at(endpoint);
	return pin < 0 ? -1 : sample.values[pin];
}



// Return the driver endpoint for one input.
int scope_driver(int endpoint)
{
	int pin = pin_at(endpoint);
	for (int i = 0; i < drafts->wires; ++i)
		if (drafts->wire[i].b == pin)
			return endpoint_at(drafts->wire[i].a);
	return -1;
}



// Use the engine's tick counter as the only time base.
int scope_tick(void)
{
	return sample.tick;
}







// Recompile after a structural edit. Resume only on an explicit restore.
static int rebuild(int resume)
{
	int error = net_build(drafts);
	if (error)
		return error;
	if (resume && net_resume(0, &sample))
		return 0;
	return net_tick(&sample, -1);
}



// Reset board and execution plan, leaving registered modules alone.
void scope_clear(void)
{
	memset(drafts, 0, sizeof *drafts);
	rebuild(0);
}



// Place only supported devices on free grid cells.
int scope_place(int cell, int kind)
{
	if (cell < 0 || cell >= CELLS || at_cell(cell) >= 0 || kind < 0 || kind >= TYPES)
		return BAD_SCOPE;
	if (board_add(drafts, model_find(models[kind]), cell % COLS, cell / COLS, "") < 0)
		return LIMIT_NET;
	return rebuild(0);
}



// Check wiring direction and reject a new fault without losing sequential state.
int scope_wire(int from, int to)
{
	int a = pin_at(from), b = pin_at(to);
	if (a < 0 || b < 0 || from % PORTS < scope_count(from / PORTS, 0) ||
	    to % PORTS >= scope_count(to / PORTS, 0))
		return BAD_PIN;
	if (scope_driver(to) >= 0)
		return DRIVE_NET;

	net_capture(0);
	if (!board_wire(drafts, a, b))
		return BAD_PIN;
	int error = rebuild(0);
	if (error)
	{
		drafts->wires--;
		rebuild(1);
	}
	return error;
}



// Disconnect one input without removing its part.
int scope_cut(int endpoint)
{
	int pin = pin_at(endpoint);
	for (int i = 0; i < drafts->wires; ++i)
	{
		if (drafts->wire[i].b != pin)
			continue;
		drafts->wire[i] = drafts->wire[--drafts->wires];
		return rebuild(0);
	}
	return BAD_PIN;
}



// Remove a part and all attached wires using the shared editor primitive.
int scope_remove(int cell)
{
	int i = at_cell(cell);
	if (i < 0)
		return BAD_SCOPE;
	board_remove(drafts, i);
	return rebuild(0);
}



// Reevaluate a changed input without advancing the automatic clocks.
int scope_flip(int cell)
{
	if (scope_kind(cell) != 0)
		return BAD_SCOPE;
	drafts->part[at_cell(cell)].initial ^= 1;
	return net_tick(&sample, 0);
}



// Advance exactly one simulation tick.
int scope_step(void)
{
	return net_tick(&sample, 1);
}







// Restore only the editor's supported board shape before executing a plan.
int scope_restore(void)
{
	if (designCount || drafts->count > CELLS || drafts->editing)
		return BAD_FILE;
	for (int i = 1; i < LABS; ++i)
		if (drafts[i].count || drafts[i].wires)
			return BAD_FILE;
	for (int i = 0; i < drafts->count; ++i)
	{
		Part *p = &drafts->part[i];
		int cell = p->y * COLS + p->x;
		if (p->x < 0 || p->x >= COLS || p->y < 0 || p->y >= CELLS/COLS ||
		    at_cell(cell) != i || scope_kind(cell) < 0)
			return BAD_FILE;
	}
	for (int i = 0; i < drafts->wires; ++i)
	{
		int from = endpoint_at(drafts->wire[i].a);
		int to = endpoint_at(drafts->wire[i].b);
		if (from % PORTS < scope_count(from / PORTS, 0) ||
		    to % PORTS >= scope_count(to / PORTS, 0) || scope_driver(to) != from)
			return BAD_FILE;
	}
	return rebuild(1);
}
