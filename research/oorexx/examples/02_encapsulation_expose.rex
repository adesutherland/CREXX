/*
 * Level O Showcase 02: Per-Defining-Class EXPOSE Isolation, USE LOCAL & >var References
 * Demonstrates that Base and Subclass each own isolated (slot, defining_class_id) OVPs
 * even when exposing attributes and stems with identical names.
 */

acct = .VaultAccount~new('VAULT-01', 1000, 'PIN-9942')
acct~deposit(250)

say 'Base state: ' acct~ledgerState
say 'Vault state:' acct~securityState
say 'Base log.1: ' acct~ledgerEntry(1)
say 'Vault log.1:' acct~securityEntry(1)
say 'Balance:    ' acct~balance

-- Peer-instance PRIVATE method access within the same defining class
peer = .VaultAccount~new('VAULT-02', 400, 'PIN-9942')
say 'Same PIN?   ' acct~matchesPeerPin(peer)

-- USE STRICT ARG + >var (.VariableReference) out-parameter swap & accumulator
low = 95
high = 12
call orderPair >low, >high
say 'Ordered:    ' low '<=' high
exit 0

::routine orderPair
  use strict arg >first, >second
  if first > second then do
    tmp = first
    first = second
    second = tmp
  end

::class LedgerAccount
::method init
  expose state log. balance
  use strict arg id, openingBalance
  state = 'OPEN:' || id
  balance = openingBalance
  log. = ''
  log.0 = 1
  log.1 = 'OPENED=' || openingBalance

::method deposit
  /* USE LOCAL keeps delta and nextIdx strictly local while auto-exposing balance & log. */
  use local delta nextIdx
  use strict arg delta
  balance += delta
  nextIdx = log.0 + 1
  log.0 = nextIdx
  log.nextIdx = 'DEPOSIT=' || delta

::method ledgerState
  expose state
  return state

::method ledgerEntry
  expose log.
  use strict arg idx
  return log.idx

::method balance
  expose balance
  return balance

::class VaultAccount subclass LedgerAccount
::method init
  /* Exposes 'state' and 'log.' in VaultAccount's own OVP without clobbering LedgerAccount! */
  expose state log. secretPin
  use strict arg id, openingBalance, pin
  self~init:super(id, openingBalance)
  state = 'LOCKED-ARMED'
  secretPin = pin
  log. = ''
  log.1 = 'SEALED_BY_VAULT'

::method securityState
  expose state
  return state

::method securityEntry
  expose log.
  use strict arg idx
  return log.idx

::method readPin private
  expose secretPin
  return secretPin

::method matchesPeerPin
  use strict arg otherVault
  /* Allowed: caller is defined on VaultAccount, so otherVault~readPin succeeds! */
  return self~readPin == otherVault~readPin
