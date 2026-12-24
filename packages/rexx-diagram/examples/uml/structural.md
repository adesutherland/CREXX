# Structural UML source

Start with `diagram 1 KIND` and choose the declarations for that kind. The
[diagram source reference](../authoring.md) covers comments, file limits and
rendering commands. Use the [object snapshot](object.objects) for instances
and links at a particular moment.

Every positioned element starts with `DIRECTIVE ID X Y`. Coordinates give
the top-left corner in whole points, with x increasing rightward and y
downward. Use one to four decimal digits with an optional leading minus
sign, from −9999 to 9999. IDs are one to 80 ASCII letters, digits, underscores
or hyphens. Element IDs are unique, and relationship IDs form a separate
namespace. Ownership, compartment and relationship references can precede
their declarations. Each file needs at least one positioned element.

| Kind | Elements and compartments | Relationships |
| --- | --- | --- |
| [`class`](class.uml) | `class ID X Y NAME`, `attribute CLASS TEXT`, `operation CLASS TEXT` | `association` (class to class), `generalization` (subclass to superclass) |
| [`component`](component.uml) | `component ID X Y NAME`, `interface ID X Y NAME` | `usage`, `realization` (both component to interface) |
| [`composite-structure`](composite-structure.uml) | `structure ID NAME`, `part ID X Y STRUCTURE ROLE : TYPE` | `connector` (parts in the same structure) |
| [`deployment`](deployment.uml) | `device ID X Y NAME`, `environment ID X Y NAME`, `deployed DEVICE_OR_ENVIRONMENT ARTIFACT` | `communication` (between devices or environments) |
| [`package`](package.uml) | `package ID X Y NAME` | `import` (public), `access` (private), both package to package |
| [`profile`](profile.uml) | `profile ID X Y NAME`, `package ID X Y NAME`, `stereotype ID X Y PROFILE NAME`, `metaclass ID X Y NAME`, `tag STEREOTYPE TEXT` | `apply` (package to profile), `extension` (stereotype to metaclass) |

Write each relationship as `DIRECTIVE ID SOURCE SIDE TARGET SIDE [LABEL]`.
Use `north`, `east`, `south` or `west` for each side and choose two distinct
elements of the required kinds. Attachment points must differ. Leave more
than 15 points between them for a generalization or realization triangle.
The renderer draws straight spans at those attachments, so adjust coordinates
and sides to clear other boxes and lines.

In component diagrams, use `SIDE@PERCENT` on the target interface to place a
usage or realization tip at a specific point, for example `south@70`. Use a
whole number from 1 to 99 without leading zeroes. North and south run from
left to right, and east and west run from top to bottom. Two explicit tips
cannot use the same percentage on the same side of an interface.

A plain side name places a single automatic tip at the middle of the side.
Multiple automatic tips on a side are spaced evenly, including the gaps at
the corners. The renderer orders them by projecting the source attachment
along the target edge, using the case-sensitive relationship ID to break ties.
If an automatic position coincides with an explicit tip, the automatic tip
moves to the middle of the free interval immediately before that position,
keeping the automatic tips in order.

Use `caption-offset RELATIONSHIP DX DY` to move a component relationship's
caption from its default position in whole points. For example,
`caption-offset watch 24 -12` moves the caption 24 points right and 12 points
up. Use the same coordinate syntax as for positioned elements. An offset may
precede or follow the relationship declaration and can appear once per
relationship. A usage caption always includes `«use»`. A realization needs
an explicit label to have a caption. The offset moves only the caption.

Each `structure` fits around one or more of its `part` elements. A part's
label needs a role and type separated by a colon. Class, deployment and
stereotype compartment rows use the owning element's ID and display the
remainder of the line. Rows stay in declaration order within their compartment.
The profile's display name qualifies each owned stereotype. Signatures,
member types, artifact names and tags are display text. Separate type
declarations are unnecessary.

Class diagrams can use `layout auto` as the first declaration after the
header and any comments. Write `class ID NAME` for the nodes and
`DIRECTIVE ID SOURCE TARGET [LABEL]` for relationships. `attribute` and
`operation` keep their existing forms. The dot positioner ranks the measured
nodes using the actual relationships, orienting generalizations to rank each
superclass before its subclass. Straight spans attach to the facing sides of
the resulting boxes. Use the coordinate form when a particular arrangement
is needed.

The reader validates the declarations, ownership references and relationship
endpoints in this subset. UML metamodel checks and interchange are outside
this source format.
