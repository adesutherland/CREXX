# Outpatient transport desk case notes

This is a fictional clinic exercise. All notes, roles and workflow changes are
invented. The case covers booking administration.

## Desk handover, current workflow

The desk logs each request for an outpatient ride. A coordinator confirms the
pickup point and a contact number with the requester. Once these details are
confirmed, the desk assigns the ride and sends the pickup details. When a
detail is missing, the desk asks for it and logs the reply against the request.
The reply goes through the same check.

## Draft change, repeat riders

The scheduling team proposes letting the desk assign a ride directly from the
request log for repeat riders, using previous pickup details. The draft does
not say how the desk would detect that the requester moved or now needs a
different pickup point. The desk lead wants to know whether an assignment
could happen before confirmation under the revised rule.

The exercise models this as one proposed extra transition. It has no booking
records, trial outcomes or data about the frequency of changed details.
