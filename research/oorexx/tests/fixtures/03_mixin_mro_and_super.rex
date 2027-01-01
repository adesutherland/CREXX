/* Conformance 03: MIXINCLASS MRO linearization & :super / :(Class) overrides */
p = .SecurePipe~new
say 'mixin_flags=' || .BufferedBase~queryMixinClass || '|' || .CompressMixin~queryMixinClass -
  || '|' || .EncryptMixin~queryMixinClass || '|' || .SecurePipe~queryMixinClass
say 'base_cls=' || .CompressMixin~baseClass~id || '|' || .SecurePipe~baseClass~id
say 'isa=' || p~isA(.SecurePipe) || '|' || p~isA(.BufferedBase) -
  || '|' || p~isA(.CompressMixin) || '|' || p~isA(.EncryptMixin)
say 'mro_chain=' || p~mode
say 'skip_enc=' || p~skipToEncrypt
say 'skip_base=' || p~skipToBase
exit 0

::class StreamBase
::method mode
  return 'Base'

::class BufferedBase subclass StreamBase
::method mode
  return 'Buffered>' || self~mode:super

::class CompressMixin mixinclass StreamBase
::method mode
  return 'Compress>' || self~mode:super

::class EncryptMixin mixinclass StreamBase
::method mode
  return 'Encrypt>' || self~mode:super

::class SecurePipe subclass BufferedBase inherit CompressMixin EncryptMixin
::method mode
  return 'Secure>' || self~mode:super

::method skipToEncrypt
  return self~mode:(.EncryptMixin)

::method skipToBase
  return self~mode:(.StreamBase)
