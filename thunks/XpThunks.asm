.386
.model flat

EXTERN _XpFlsAlloc@4:PROC
EXTERN _XpFlsFree@4:PROC
EXTERN _XpFlsGetValue@4:PROC
EXTERN _XpFlsSetValue@8:PROC
EXTERN _XpInitializeCriticalSectionEx@12:PROC

.data
PUBLIC __imp__FlsAlloc@4
PUBLIC __imp__FlsFree@4
PUBLIC __imp__FlsGetValue@4
PUBLIC __imp__FlsSetValue@8
PUBLIC __imp__InitializeCriticalSectionEx@12

__imp__FlsAlloc@4                    DD _XpFlsAlloc@4
__imp__FlsFree@4                     DD _XpFlsFree@4
__imp__FlsGetValue@4                 DD _XpFlsGetValue@4
__imp__FlsSetValue@8                 DD _XpFlsSetValue@8
__imp__InitializeCriticalSectionEx@12 DD _XpInitializeCriticalSectionEx@12

END
