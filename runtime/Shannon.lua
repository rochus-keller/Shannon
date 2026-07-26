-- Shannon runtime: logical time, processes, signals, patterns, MIDI output

local ffi = require("ffi")
local floor = math.floor
local K = {}

ffi.cdef[[ typedef void (*shn_emit_t)(int, int, int, int, int, int); ]]
local cemit = ffi.cast("shn_emit_t", KAN_EMIT)

local NOTEOFF, NOTEON, CONTROL, PROGRAM, BEND, TEMPO = 0x80, 0x90, 0xb0, 0xc0, 0xe0, 0x100
 
K.PPQ = 480
K.W, K.H, K.Q, K.E, K.S, K.T = 1920, 960, 480, 240, 120, 60
K.now = 0
K.bpm = 120
K.params = KAN_PARAMS or {}

-- entries: { t, k (0 = note off, 1 = wake), s (sequence), ... }
local heap, hn, seqc = {}, 0, 0

local function less(a, b)
   if a.t ~= b.t then return a.t < b.t end
   if a.k ~= b.k then return a.k < b.k end
   return a.s < b.s
end

local function hpush(e)
   seqc = seqc + 1
   e.s = seqc
   hn = hn + 1
   local i = hn
   while i > 1 do
      local p = floor(i / 2)
      if less(e, heap[p]) then heap[i] = heap[p]; i = p else break end
   end
   heap[i] = e
end

local function hpop()
   local top = heap[1]
   local last = heap[hn]
   heap[hn] = nil
   hn = hn - 1
   if hn > 0 then
      local i = 1
      while true do
         local l = 2 * i
         if l > hn then break end
         local r = l + 1
         local c = ( r <= hn and less(heap[r], heap[l]) ) and r or l
         if less(heap[c], last) then heap[i] = heap[c]; i = c else break end
      end
      heap[i] = last
   end
   return top
end

-- Park-Miller minimal standard
local function rnext(p)
   p.seed = ( p.seed * 16807 ) % 2147483647
   return p.seed
end

local function mkseed(a, b)
   local s = ( a * 31 + b * 7919 + 12345 ) % 2147483647
   if s <= 0 then s = s + 2147483646 end
   return s
end

local current = nil
local nlive = 0
local npending = 0 -- note offs in the heap
local root = { env = { chan = 0, transpose = 0, vel = 0 }, seed = mkseed(KAN_SEED or 1, 0),
               nspawn = 0, kids = {}, offs = {}, name = "root" }

local function newproc(f, parent, env, args, nargs)
   local penv = parent.env
   local e = setmetatable(env or {}, { __index = penv })
   parent.nspawn = parent.nspawn + 1
   local p = { env = e, parent = parent, kids = {}, offs = {}, nspawn = 0,
               seed = mkseed(parent.seed, parent.nspawn) }
   for i = 1, 3 do rnext(p) end
   p.co = coroutine.create(function() return f(unpack(args, 1, nargs)) end)
   local kids = parent.kids
   kids[#kids + 1] = p
   if #kids > 64 then
      local j = 0
      for i = 1, #kids do
         if not kids[i].dead then j = j + 1; kids[j] = kids[i] end
      end
      for i = j + 1, #kids do kids[i] = nil end
   end
   nlive = nlive + 1
   return p
end

local function schedule(p, t)
   local e = { t = t, k = 1, p = p }
   p.wake = e
   hpush(e)
end

local function block()
   local p = current
   p.blocked = true
   return coroutine.yield()
end

local function wakeup(p, v)
   if p.dead or not p.blocked then return end
   p.blocked = false
   p.rv = v
   schedule(p, K.now)
end

local function release(p)
   local offs = p.offs
   for i = 1, #offs do
      local e = offs[i]
      if not e.done then
         e.done = true
         npending = npending - 1
         K.noteoff(e.ch, e.key)
      end
   end
   p.offs = {}
end

local function finish(p)
   if p.dead then return end
   p.dead = true
   p.wake = nil
   nlive = nlive - 1
   local f = p.onexit
   p.onexit = nil
   if f then f(p) end
end

function K.kill(p)
   if p == nil or p.dead then return end
   local kids = p.kids
   for i = 1, #kids do K.kill(kids[i]) end
   release(p)
   finish(p)
end

local function selfcheck()
   if current and current.dead then
      while true do coroutine.yield() end
   end
end

function K.current() return current end

function K.start(f, ...)
   local parent = current or root
   local p = newproc(f, parent, nil, { ... }, select("#", ...))
   schedule(p, K.now)
   return p
end

function K.wait(d)
   d = floor(d + 0.5)
   if d < 0 then error("negative wait", 2) end
   schedule(current, K.now + d)
   coroutine.yield()
end

function K.waituntil(t)
   if t > K.now then K.wait(t - K.now) end
end

-- run all fs concurrently; return when all are done, or when the first is done if opt.first,
-- or when opt.untilsig is emitted; the remaining branches are aborted.
function K.par(fs, opt)
   local me = current
   local n = #fs
   if n == 0 then return end
   local kids, left, closed = {}, n, false
   local first = opt and opt.first
   local sub
   local function close()
      if closed then return end
      closed = true
      if sub then sub.dead = true end
      for i = 1, #kids do K.kill(kids[i]) end
      wakeup(me)
   end
   for i = 1, n do
      local f = fs[i]
      local env = opt and opt.envs and opt.envs[i]
      local k = newproc(f, me, env, {}, 0)
      k.onexit = function()
         left = left - 1
         if first or left == 0 then close() end
      end
      kids[i] = k
      schedule(k, K.now)
   end
   if opt and opt.untilsig then
      sub = K.subscribe(opt.untilsig, close)
   end
   block()
   closed = true
   if sub then sub.dead = true end
end

function K.during(d, f)
   d = floor(d + 0.5)
   local span = { K.now, d }
   K.par({ f, function() K.wait(d) end }, { first = true, envs = { { span = span }, {} } })
end

-- position of now in the innermost during block, 0..1
function K.progress()
   local sp = current.env.span
   if sp == nil then error("progress outside of a during block", 2) end
   local x = ( K.now - sp[1] ) / sp[2]
   if x < 0 then return 0 elseif x > 1 then return 1 end
   return x
end

-- fraction of the innermost during block in ticks
function K.pct(x)
   local sp = current.env.span
   if sp == nil then error("percentage outside of a during block", 2) end
   return floor(sp[2] * x / 100 + 0.5)
end

function K.spanend()
   local sp = current.env.span
   return sp[1] + sp[2]
end


function K.signal(name) return { name = name, subs = {} } end

function K.subscribe(sig, f)
   local sub = { f = f }
   sig.subs[#sig.subs + 1] = sub
   return sub
end

function K.emit(sig, v)
   local subs = sig.subs
   sig.subs = {}
   for i = 1, #subs do
      local s = subs[i]
      if not s.dead then s.dead = true; s.f(v) end
   end
   selfcheck()
end

function K.await(sig)
   local me = current
   K.subscribe(sig, function(v) wakeup(me, v) end)
   return block()
end


function K.with(t, f, ...)
   local p = current
   local old = p.env
   p.env = setmetatable(t, { __index = old })
   local ok, err = pcall(f, ...)
   p.env = old
   if not ok then error(err, 0) end
end

function K.env(k) return current.env[k] end


function K.rand(lo, hi)
   local p = current or root
   return lo + rnext(p) % ( hi - lo + 1 )
end

function K.randf(lo, hi)
   local p = current or root
   return lo + ( hi - lo ) * ( rnext(p) / 2147483647 )
end

function K.chance(x)
   return K.randf(0, 1) < x
end

function K.pick(t)
   return t[K.rand(1, #t)]
end


function K.sec(x) return floor(x * K.bpm / 60 * K.PPQ + 0.5) end
function K.bars(n) return floor(n * K.W + 0.5) end


local sounding = {}

local function emit(type, ch, d1, d2, val)
   cemit(type, K.now, ch, d1, d2, val or 0)
end

function K.noteoff(ch, key)
   local i = ch * 128 + key
   local n = sounding[i] or 0
   if n <= 1 then
      sounding[i] = nil
      if n == 1 then emit(NOTEOFF, ch, key, 0) end
   else
      sounding[i] = n - 1
   end
end

local function fold(key, reg)
   local lo, hi = reg[1], reg[2]
   while key > hi do key = key - 12 end
   while key < lo do key = key + 12 end
   return key
end

-- note(key, vel, len [, chan]) sounds now, the env applies transpose, vel, register and chan
function K.note(key, vel, len, ch)
   local p = current
   local env = p.env
   ch = ch or env.chan
   key = key + env.transpose
   if env.register then key = fold(key, env.register) end
   if key < 0 then key = 0 elseif key > 127 then key = 127 end
   vel = floor(vel + env.vel + 0.5)
   if vel < 1 then vel = 1 elseif vel > 127 then vel = 127 end
   len = floor(len + 0.5)
   if len < 1 then len = 1 end
   local i = ch * 128 + key
   local n = sounding[i] or 0
   if n > 0 then emit(NOTEOFF, ch, key, 0) end
   emit(NOTEON, ch, key, vel)
   sounding[i] = n + 1
   local e = { t = K.now + len, k = 0, ch = ch, key = key }
   hpush(e)
   npending = npending + 1
   local offs = p.offs
   offs[#offs + 1] = e
   if #offs > 64 then
      local j = 0
      for k = 1, #offs do
         if not offs[k].done then j = j + 1; offs[j] = offs[k] end
      end
      for k = j + 1, #offs do offs[k] = nil end
   end
   return key
end

function K.cc(num, val, ch)
   emit(CONTROL, ch or current.env.chan, num, val)
end

function K.program(prog, ch, bank)
   ch = ch or current.env.chan
   if bank then emit(CONTROL, ch, 0, bank) end
   emit(PROGRAM, ch, prog, 0)
end

function K.bend(val, ch)
   emit(BEND, ch or current.env.chan, 0, 0, val)
end

function K.tempo(bpm)
   K.bpm = bpm
   emit(TEMPO, 0, 0, 0, floor(60000000 / bpm + 0.5))
end


local P = {}
K.P = P

local Cycle = {}
Cycle.__index = Cycle
function P.cycle(t) return setmetatable({ v = t, i = 0 }, Cycle) end
function Cycle:next()
   local i = self.i
   self.i = i + 1
   return self.v[i % #self.v + 1]
end
function Cycle:period() return #self.v end

-- shuffled cycle, reshuffled each period
local Heap = {}
Heap.__index = Heap
function P.heap(t) return setmetatable({ v = t, o = {}, i = 0 }, Heap) end
function Heap:next()
   local n = #self.v
   if self.i % n == 0 then
      local o = {}
      for k = 1, n do o[k] = self.v[k] end
      for k = n, 2, -1 do
         local j = K.rand(1, k)
         o[k], o[j] = o[j], o[k]
      end
      self.o = o
   end
   local i = self.i % n + 1
   self.i = self.i + 1
   return self.o[i]
end
function Heap:period() return #self.v end

-- masks are 0-based arrays of booleans with length n
function P.mask(s)
   local m = { n = #s }
   for i = 1, #s do m[i - 1] = s:sub(i, i) ~= "." end
   return m
end

function P.euclid(k, n, rot)
   local m = { n = n }
   rot = rot or 0
   for i = 0, n - 1 do
      local j = ( i + rot ) % n
      m[i] = floor(( j * k ) / n) ~= floor(( ( j + 1 ) * k ) / n)
   end
   return m
end

function P.complement(m)
   local r = { n = m.n }
   for i = 0, m.n - 1 do r[i] = not m[i] end
   return r
end

function P.rotate(m, k)
   local r = { n = m.n }
   for i = 0, m.n - 1 do r[i] = m[( i + k ) % m.n] end
   return r
end

function P.rank(m, i)
   if not m[i] then return 0 end
   local c = 0
   for k = 0, i do if m[k] then c = c + 1 end end
   return c
end

function P.onsets(m)
   local c = 0
   for k = 0, m.n - 1 do if m[k] then c = c + 1 end end
   return c
end

-- control curves over progress x in 0..1
function P.arch(lo, hi, rise, fall)
   return function(x)
      if x < rise then return lo + ( hi - lo ) * x / rise end
      if x > 1 - fall then return lo + ( hi - lo ) * ( 1 - x ) / fall end
      return hi
   end
end

function P.line(a, b)
   return function(x) return a + ( b - a ) * x end
end

function P.sine(lo, hi, period)
   return function(t) return lo + ( hi - lo ) * ( 0.5 + 0.5 * math.sin(2 * math.pi * t / period) ) end
end


-- CC11 swell along a sine arch over len ticks, steps+1 values
function K.swell(len, lo, hi, ch, steps)
   steps = steps or 16
   local t0 = K.now
   for i = 0, steps do
      local x = i / steps
      local v = floor(lo + math.sin(math.pi * x) * ( hi - lo ))
      if v < 0 then v = 0 elseif v > 127 then v = 127 end
      K.waituntil(t0 + floor(x * len))
      K.cc(11, v, ch)
   end
end


function K.piece(f, ...)
   K.start(f, ...)
end

function K.run_until(t)
   while hn > 0 and heap[1].t < t do
      local e = hpop()
      if e.k == 0 then
         if not e.done then
            e.done = true
            npending = npending - 1
            K.now = e.t
            K.noteoff(e.ch, e.key)
         end
      else
         local p = e.p
         if p.wake == e and not p.dead then
            p.wake = nil
            K.now = e.t
            current = p
            local rv = p.rv
            p.rv = nil
            local ok, err = coroutine.resume(p.co, rv)
            current = nil
            if not ok then error(debug.traceback(p.co, tostring(err)), 0) end
            if coroutine.status(p.co) == "dead" then finish(p) end
         end
      end
   end
   return nlive > 0 or npending > 0
end

return K
